#pragma once

#if !defined(__APPLE__)
#error "The Metal backend is Apple only; build with DH_ENABLE_METAL=OFF"
#endif

#include <array>
#include <cstdint>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/Buffer.h"

namespace MTL
{
    class Buffer;
}

namespace DH
{
    // CPU writable buffer (shared storage on unified memory, managed otherwise) for both Static
    // and Dynamic memory.
    //
    // As with Vulkan, an Update made while a frame is being recorded is seen by the whole frame.
    //
    // Static and Storage buffers have one copy: Update waits for submitted GPU work to finish
    // before writing. Dynamic buffers (per frame uniforms) have FRAME_COPIES copies so Update does
    // not stall on frames still on the GPU: when the latest copy is in use by an earlier frame,
    // the next copy becomes the latest (its contents brought forward first unless the whole buffer
    // is written). The only wait left is when the buffer was already bound earlier in the current
    // frame, which keeps the whole-frame rule; that falls back to waiting for the GPU.
    class DH_API MetalBuffer : public Buffer
    {
      public:
        static constexpr uint32_t FRAME_COPIES = 3;

        MetalBuffer(const BufferDesc& desc, const void* initialData);
        MetalBuffer(const MetalBuffer&) = delete;
        ~MetalBuffer() override;

        void Update(const void* data, size_t size, size_t offset = 0) override;
        void Read(void* dst, size_t size, size_t offset = 0) override;
        void Resize(size_t newSize, const void* data = nullptr) override;

        [[nodiscard]] size_t GetSize() const override { return mDesc.size; }
        [[nodiscard]] const BufferDesc& GetDesc() const override { return mDesc; }
        [[nodiscard]] void* GetNativeHandle() const override { return GetMetalBuffer(); }

        // The latest copy
        [[nodiscard]] MTL::Buffer* GetMetalBuffer() const { return mCopies[mLatest].buffer; }
        // The latest copy, recorded as used by the current frame: call when encoding it
        [[nodiscard]] MTL::Buffer* UseMetalBuffer() const;

      private:
        struct Copy
        {
            MTL::Buffer* buffer = nullptr;
            uint64_t lastUsedFrame = 0; // The last frame that bound it (0: none)
        };

        void Allocate(const void* data);
        void Release();
        void Write(MTL::Buffer* buffer, const void* data, size_t size, size_t offset);

        BufferDesc mDesc;
        uint32_t mCopyCount = 1;
        mutable std::array<Copy, FRAME_COPIES> mCopies{};
        uint32_t mLatest = 0;
        uint64_t mLatestFrame = 0; // The frame the latest copy became the latest (or was written in place)
    };
}
