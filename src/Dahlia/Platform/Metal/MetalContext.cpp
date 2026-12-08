#include <stdexcept>

#include <GLFW/glfw3.h>

#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>

#include "Dahlia/Graphics/GraphicsPipeline.h"
#include "Dahlia/Platform/Metal/MetalCommandList.h"
#include "Dahlia/Platform/Metal/MetalContext.h"

namespace DH
{
    MetalGPUContext::MetalGPUContext(bool headless)
      : GPUContext(headless)
    {
        mDevice = MTL::CreateSystemDefaultDevice();
        if (mDevice == nullptr)
            throw std::runtime_error("No Metal device is available");
        mQueue = mDevice->newCommandQueue();

        mLimits.maxTextureSize = 16384; // All Mac GPU families
        mLimits.maxColourAttachments = 8;
        mLimits.supportedSampleCounts = 1;
        for (uint32_t samples = 2; samples <= 8; samples <<= 1)
            if (mDevice->supportsTextureSampleCount(samples))
                mLimits.supportedSampleCounts |= samples;
        mLimits.maxBindGroups = MAX_BIND_GROUPS;
        mLimits.maxPushConstantSize = MAX_PUSH_CONSTANT_SIZE;
        mLimits.textureOriginBottomLeft = false;

        mLimits.supportsCompute = true;
        mLimits.maxComputeWorkgroupInvocations = (uint32_t)mDevice->maxThreadsPerThreadgroup().width;
        // Metal requires buffer offsets used by shaders to be 4 byte aligned (16 on some GPUs for
        // vector types); 16 is safe everywhere
        mLimits.minStorageBufferOffsetAlignment = 16;
        mLimits.supportsFloat64 = false; // Apple GPUs have no fp64
    }

    void MetalGPUContext::SetLastCommandBuffer(MTL::CommandBuffer* commandBuffer)
    {
        commandBuffer->retain();
        if (mLastCommandBuffer != nullptr)
            mLastCommandBuffer->release();
        mLastCommandBuffer = commandBuffer;
    }

    void MetalGPUContext::WaitIdle()
    {
        if (mLastCommandBuffer != nullptr)
            mLastCommandBuffer->waitUntilCompleted();
    }

    void MetalGPUContext::SubmitBlit(const std::function<void(MTL::BlitCommandEncoder*)>& encode)
    {
        NS::AutoreleasePool* pool = NS::AutoreleasePool::alloc()->init();
        MTL::CommandBuffer* commandBuffer = mQueue->commandBuffer();
        MTL::BlitCommandEncoder* blit = commandBuffer->blitCommandEncoder();
        encode(blit);
        blit->endEncoding();
        commandBuffer->commit();
        commandBuffer->waitUntilCompleted();
        pool->release();
    }

    void MetalGPUContext::SubmitCompute(const std::function<void(CommandList&)>& record)
    {
        NS::AutoreleasePool* pool = NS::AutoreleasePool::alloc()->init();
        MTL::CommandBuffer* commandBuffer = mQueue->commandBuffer();
        MetalCommandList list;
        list.Begin(commandBuffer, nullptr, nullptr);
        try
        {
            record(list);
            list.Finish();
        }
        catch (...)
        {
            list.Finish();
            pool->release();
            throw;
        }
        commandBuffer->commit();
        commandBuffer->waitUntilCompleted();
        pool->release();
    }

    std::string MetalGPUContext::GetVersionStr()
    {
        return mDevice->supportsFamily(MTL::GPUFamilyMetal3) ? "3" : "2";
    }

    std::string MetalGPUContext::GetVendorStr()
    {
        return mDevice->name()->utf8String();
    }

    std::string MetalGPUContext::GetShadingVersionStr()
    {
        return "MSL 2.4 (SPIR-V via SPIRV-Cross)";
    }

    void MetalGPUContext::DestroyContext()
    {
        WaitIdle();
        if (mLastCommandBuffer != nullptr)
            mLastCommandBuffer->release();
        mQueue->release();
        mDevice->release();

        if (!mHeadless)
            glfwTerminate();
        delete this;
    }
}
