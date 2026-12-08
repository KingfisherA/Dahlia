#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "Dahlia/Dahlia-API.h"

namespace DH
{
    class CommandList;

    enum class GraphicsAPI { OpenGL = 0, Vulkan = 1, Metal = 2 };

    struct DH_API GPULimits
    {
        uint32_t maxTextureSize = 0;
        uint32_t maxColourAttachments = 0;
        uint32_t maxBindGroups = 4;
        uint32_t maxPushConstantSize = 128;

        // Sample counts a framebuffer (colour and depth attachments) can be created with, as a
        // mask of the counts themselves: bit N set means N samples are supported. 1 is always set.
        uint32_t supportedSampleCounts = 1;

        [[nodiscard]] bool SupportsSampleCount(uint32_t samples) const
        {
            // Powers of two only (1, 2, 4, 8, ...)
            return samples != 0 && (samples & (samples - 1)) == 0 && samples < 32 &&
                   (supportedSampleCounts & samples) != 0;
        }

        // Largest supported sample count
        [[nodiscard]] uint32_t MaxSampleCount() const
        {
            uint32_t max = 1;
            for (uint32_t samples = 2; samples < 32; samples <<= 1)
                if (supportedSampleCounts & samples)
                    max = samples;
            return max;
        }

        // True if row 0 of a rendered texture is the bottom of the image (OpenGL). Flip V when
        // displaying render target textures (e.g. with ImGui::Image).
        bool textureOriginBottomLeft = false;

        // Compute shaders and storage buffers. Vulkan and Metal only; false on OpenGL, where every
        // compute entry point throws.
        bool supportsCompute = false;
        // Largest local_size_x * local_size_y * local_size_z a compute shader may declare
        uint32_t maxComputeWorkgroupInvocations = 0;
        // Storage buffer bind group entry offsets must be a multiple of this
        uint32_t minStorageBufferOffsetAlignment = 1;
        // 64 bit floats (`double`) in shaders. Vulkan devices with shaderFloat64 only; always
        // false on Metal (Apple GPUs have no fp64) and OpenGL.
        bool supportsFloat64 = false;
    };

    // Throws the error raised when compute is used on the OpenGL backend
    [[noreturn]] DH_API void ThrowComputeUnsupported();

    // The device. Owns API level state (instance/device/queues, or the GL context) but no render
    // state: fixed function state lives in GraphicsPipeline objects and drawing goes through a
    // CommandList obtained from Display::BeginFrame.
    class DH_API GPUContext
    {
      public:
        explicit GPUContext(bool headless = false);
        virtual ~GPUContext();

        static GPUContext* Create(const GraphicsAPI api, uint32_t major, uint32_t minor);

        // A compute only context with no window system: GLFW is not initialised and no Display can
        // be created, so it may be used from any thread and by libraries. Work is submitted with
        // SubmitCompute. Vulkan (1.3 or newer) and Metal only.
        static GPUContext* CreateHeadless(const GraphicsAPI api, uint32_t major = 1, uint32_t minor = 3);

        // True if a context exists (Create or CreateHeadless was called and it is not destroyed)
        static bool Exists() { return sCurrentContext != nullptr; }

        [[nodiscard]] bool IsHeadless() const { return mHeadless; }

        template<typename T = GPUContext>
        static T* Get()
        {
            return static_cast<T*>(sCurrentContext);
        }
        static GraphicsAPI GetAPI() { return sCurrentContext->GetContextAPI(); }

        [[nodiscard]] virtual GraphicsAPI GetContextAPI() const = 0;

        // OpenGL: nullptr, Vulkan: VkDevice, Metal: MTL::Device*
        [[nodiscard]] virtual void* GetNativeDevice() = 0;
        [[nodiscard]] virtual const GPULimits& GetLimits() const = 0;

        // Block until the GPU has finished all submitted work
        virtual void WaitIdle() = 0;

        // Records compute work into a one-off command list, submits it and waits for it to
        // finish. Render passes may target framebuffers but not the display's back buffer.
        // Throws on OpenGL.
        virtual void SubmitCompute(const std::function<void(CommandList&)>& record) = 0;

        virtual std::string GetVersionStr() = 0;
        // The company that makes the device, e.g. "NVIDIA", "Apple" or "Mesa" (OpenGL's GL_VENDOR)
        virtual std::string GetVendorStr() = 0;
        // The device rendering, e.g. "NVIDIA GeForce RTX 4080", "Apple M2" or
        // "llvmpipe (LLVM 23.1.5, 128 bits)": Vulkan's deviceName, OpenGL's GL_RENDERER or Metal's
        // device name
        virtual std::string GetDeviceName() = 0;
        virtual std::string GetShadingVersionStr() = 0;

        // True when the device renders on the CPU: Mesa's llvmpipe, lavapipe or softpipe,
        // SwiftShader, the Microsoft Basic Render Driver, or (Vulkan) any CPU device type. Much
        // slower than a GPU, so applications may want to cut down their heaviest work.
        [[nodiscard]] virtual bool IsSoftwareRenderer();

        // True if a device name is one of the software renderers above (case insensitive)
        [[nodiscard]] static bool IsSoftwareRendererName(std::string_view deviceName);

        virtual void DestroyContext() = 0;

      protected:
        bool mHeadless = false;

      private:
        static GPUContext* sCurrentContext;
    };
}
