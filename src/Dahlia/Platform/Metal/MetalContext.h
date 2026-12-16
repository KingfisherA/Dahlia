#pragma once

#if !defined(__APPLE__)
#error "The Metal backend is Apple only; build with DH_ENABLE_METAL=OFF"
#endif

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Platform/GPUContext.h"

namespace MTL
{
    class Device;
    class CommandQueue;
    class CommandBuffer;
    class BlitCommandEncoder;
}

namespace DH
{
    // Metal retains every resource a command buffer references, so resources can be released at
    // any time without deferred destruction.
    class DH_API MetalGPUContext : public GPUContext
    {
      public:
        explicit MetalGPUContext(bool headless = false);
        MetalGPUContext(const MetalGPUContext&) = delete;
        MetalGPUContext(MetalGPUContext&&) noexcept = delete;

        [[nodiscard]] GraphicsAPI GetContextAPI() const override { return GraphicsAPI::Metal; }

        [[nodiscard]] void* GetNativeDevice() override { return reinterpret_cast<void*>(mDevice); }
        [[nodiscard]] MTL::Device* GetMetalDevice() const { return mDevice; }
        [[nodiscard]] MTL::CommandQueue* GetCommandQueue() const { return mQueue; }
        [[nodiscard]] const GPULimits& GetLimits() const override { return mLimits; }

        // Waits for the most recently committed command buffer (and so all earlier ones)
        void WaitIdle() override;
        [[nodiscard]] bool SupportsGPUTiming() const override;
        void SubmitCompute(const std::function<void(CommandList&)>& record) override;

        std::string GetVersionStr() override;
        std::string GetVendorStr() override;
        std::string GetDeviceName() override;
        std::string GetShadingVersionStr() override;

        void DestroyContext() override;

        // Called by the display when a frame's command buffer is committed
        void SetLastCommandBuffer(MTL::CommandBuffer* commandBuffer);

        // Frame tracking, so Dynamic buffers can be written while earlier frames are still on the
        // GPU (see MetalBuffer). Frames are numbered from 1; the current frame is the one the next
        // display commit submits, whether or not it is being recorded yet.
        [[nodiscard]] uint64_t GetCurrentFrame() const { return mSubmittedFrames + 1; }
        [[nodiscard]] uint64_t GetCompletedFrame() const { return mCompletedFrame.load(std::memory_order_acquire); }
        // Called by the display before committing the current frame's command buffer: numbers the
        // frame and records when the GPU finishes it
        void BeginFrameCommit(MTL::CommandBuffer* commandBuffer);
        // Blocks until the GPU has finished frame `frame` (a frame already committed)
        void WaitForFrame(uint64_t frame);

        // Encodes blit work in a one-off command buffer and waits for it to finish
        void SubmitBlit(const std::function<void(MTL::BlitCommandEncoder*)>& encode);

      private:
        MTL::Device* mDevice = nullptr;
        MTL::CommandQueue* mQueue = nullptr;
        MTL::CommandBuffer* mLastCommandBuffer = nullptr;
        GPULimits mLimits;

        uint64_t mSubmittedFrames = 0;
        std::atomic<uint64_t> mCompletedFrame = 0;
        std::mutex mFrameMutex;
        std::condition_variable mFrameCompleted;
    };
}
