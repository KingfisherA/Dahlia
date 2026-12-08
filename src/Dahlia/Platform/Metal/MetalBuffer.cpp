#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "Dahlia/Platform/Metal/MetalBuffer.h"
#include "Dahlia/Platform/Metal/MetalCommon.h"
#include "Dahlia/Platform/Metal/MetalContext.h"

namespace DH
{
    MetalBuffer::MetalBuffer(const BufferDesc& desc, const void* initialData)
      : mDesc(desc)
    {
        // GPU written (Storage) buffers keep one copy: bringing a copy forward on the CPU could
        // read it before the GPU's writes land
        mCopyCount = desc.memory == BufferMemory::Dynamic && !(desc.usage & BufferUsage::Storage)
                       ? FRAME_COPIES
                       : 1;
        Allocate(initialData);
    }

    MetalBuffer::~MetalBuffer()
    {
        Release();
    }

    void MetalBuffer::Allocate(const void* data)
    {
        MTL::Device* device = GPUContext::Get<MetalGPUContext>()->GetMetalDevice();
        const size_t size = std::max<size_t>(mDesc.size, 4);
        const MTL::ResourceOptions options = MTLConv::CPUWriteStorage(device);

        // Only the first copy gets the data; the others are filled when they become the latest
        for (uint32_t i = 0; i < mCopyCount; ++i)
            mCopies[i].buffer = i == 0 && data != nullptr ? device->newBuffer(data, size, options)
                                                          : device->newBuffer(size, options);
        mLatest = 0;
        mLatestFrame = 0;
    }

    void MetalBuffer::Release()
    {
        for (Copy& copy : mCopies)
        {
            if (copy.buffer != nullptr)
                copy.buffer->release();
            copy = {};
        }
    }

    MTL::Buffer* MetalBuffer::UseMetalBuffer() const
    {
        Copy& latest = mCopies[mLatest];
        latest.lastUsedFrame = GPUContext::Get<MetalGPUContext>()->GetCurrentFrame();
        return latest.buffer;
    }

    void MetalBuffer::Write(MTL::Buffer* buffer, const void* data, size_t size, size_t offset)
    {
        std::memcpy(static_cast<uint8_t*>(buffer->contents()) + offset, data, size);
        if (buffer->storageMode() == MTL::StorageModeManaged)
            buffer->didModifyRange(NS::Range::Make(offset, size));
    }

    void MetalBuffer::Update(const void* data, size_t size, size_t offset)
    {
        if (offset + size > mDesc.size)
            throw std::out_of_range("MetalBuffer::Update writes past the end of the buffer");
        if (size == 0)
            return;

        auto* ctx = GPUContext::Get<MetalGPUContext>();
        if (mCopyCount == 1)
        {
            // Frames in flight may still read this memory
            ctx->WaitIdle();
            Write(mCopies[0].buffer, data, size, offset);
            return;
        }

        const uint64_t frame = ctx->GetCurrentFrame();
        const uint64_t completed = ctx->GetCompletedFrame();
        Copy& latest = mCopies[mLatest];

        // In place: the latest copy is only used by this (uncommitted) frame, or by finished ones
        if (mLatestFrame == frame || latest.lastUsedFrame <= completed)
        {
            Write(latest.buffer, data, size, offset);
            mLatestFrame = frame;
            return;
        }

        // Bound earlier this frame and by a frame still on the GPU: the whole frame must see this
        // write, so wait for the GPU and write in place
        if (latest.lastUsedFrame == frame)
        {
            ctx->WaitIdle();
            Write(latest.buffer, data, size, offset);
            mLatestFrame = frame;
            return;
        }

        // The latest copy is in use by an earlier frame: move on to the next copy
        const uint32_t next = (mLatest + 1) % mCopyCount;
        Copy& target = mCopies[next];
        if (target.lastUsedFrame > completed)
            ctx->WaitForFrame(target.lastUsedFrame); // Only when the CPU is FRAME_COPIES frames ahead
        if (offset != 0 || size != mDesc.size)
            Write(target.buffer, latest.buffer->contents(), mDesc.size, 0);
        Write(target.buffer, data, size, offset);
        mLatest = next;
        mLatestFrame = frame;
    }

    void MetalBuffer::Read(void* dst, size_t size, size_t offset)
    {
        if (offset + size > mDesc.size)
            throw std::out_of_range("MetalBuffer::Read reads past the end of the buffer");
        if (size == 0)
            return;

        auto* ctx = GPUContext::Get<MetalGPUContext>();
        ctx->WaitIdle();
        MTL::Buffer* buffer = GetMetalBuffer();
        // Managed buffers (discrete GPUs) need GPU writes copied back to the CPU side
        if (buffer->storageMode() == MTL::StorageModeManaged)
            ctx->SubmitBlit([buffer](MTL::BlitCommandEncoder* blit) { blit->synchronizeResource(buffer); });
        std::memcpy(dst, static_cast<const uint8_t*>(buffer->contents()) + offset, size);
    }

    void MetalBuffer::Resize(size_t newSize, const void* data)
    {
        // Metal retains buffers referenced by submitted work, so the old copies can go now
        Release();
        mDesc.size = newSize;
        Allocate(data);
    }
}
