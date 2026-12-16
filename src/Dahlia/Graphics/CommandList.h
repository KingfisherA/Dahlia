#pragma once

#include <cstdint>

#include <glm/vec4.hpp>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/GraphicsTypes.h"

namespace DH
{
    class Buffer;
    class BindGroup;
    class ComputePipeline;
    class Framebuffer;
    class GraphicsPipeline;

    struct DH_API RenderPassDesc
    {
        // nullptr renders to the display's current back buffer
        Framebuffer* target = nullptr;

        LoadOp colourLoadOp = LoadOp::Clear;
        glm::vec4 clearColour{ 0.0f, 0.0f, 0.0f, 1.0f }; // Applied to every colour attachment

        LoadOp depthLoadOp = LoadOp::Clear;
        float clearDepth = 1.0f;
        uint32_t clearStencil = 0;
    };

    // Records rendering and compute commands. Obtained from Display::BeginFrame, or passed to the
    // callback of GPUContext::SubmitCompute.
    //   OpenGL: executes each call immediately on the context (nothing is recorded); no compute
    //   Vulkan: records into the frame's VkCommandBuffer (dynamic rendering)
    //   Metal:  MTLCommandBuffer, one MTLRenderCommandEncoder per render pass and a
    //           MTLComputeCommandEncoder for each run of dispatches between passes
    //
    // All draw state (pipeline, vertex/index buffers, bind groups, push constants) must be set
    // inside a render pass and is reset when the pass ends.
    //
    // Compute (Vulkan and Metal only; throws on OpenGL) is recorded outside render passes:
    // BindPipeline(ComputePipeline), then BindGroup / PushConstants, which target the compute
    // state when called outside a pass, then Dispatch. Compute state is reset when a render pass
    // begins. Synchronisation is automatic: draws and dispatches recorded after a Dispatch see its
    // writes, a Dispatch waits for earlier draws and dispatches, and Buffer::Read sees the results.
    class DH_API CommandList
    {
      public:
        virtual ~CommandList() = default;

        // Also sets the viewport and scissor to cover the whole target
        virtual void BeginRenderPass(const RenderPassDesc& desc) = 0;
        virtual void EndRenderPass() = 0;

        // Times the GPU's work on the commands between them while GPU timing is on (see
        // GPUContext::SetGPUTimingEnabled), as one region named `name` (copied). Outside render passes,
        // and not nested.
        // Metal times whole render passes and compute encoders (its GPUs sample only at their
        // boundaries), so put the region's passes inside it; each is counted from when the last
        // ended, as Apple GPUs overlap a pass with those before it. Does nothing where timing is off.
        virtual void BeginTimer(const char* name) { (void)name; }
        virtual void EndTimer() {}

        // {x, y, width, height} in pixels, origin at the top left of the target
        virtual void SetViewport(const glm::vec4& viewport) = 0;
        virtual void SetScissor(const glm::ivec4& scissor) = 0;

        virtual void BindPipeline(const GraphicsPipeline& pipeline) = 0;
        // Outside a render pass only
        virtual void BindPipeline(const ComputePipeline& pipeline) = 0;
        virtual void BindVertexBuffer(uint32_t binding, const Buffer& buffer, size_t offset = 0) = 0;
        virtual void BindIndexBuffer(const Buffer& buffer, IndexType type, size_t offset = 0) = 0;
        virtual void BindGroup(uint32_t set, const DH::BindGroup& group) = 0;
        // Overwrites bytes [0, size) of the bound pipeline's push constant block
        virtual void PushConstants(const void* data, uint32_t size) = 0;

        virtual void Draw(uint32_t vertexCount,
                          uint32_t instanceCount = 1,
                          uint32_t firstVertex = 0,
                          uint32_t firstInstance = 0) = 0;
        virtual void DrawIndexed(uint32_t indexCount,
                                 uint32_t instanceCount = 1,
                                 uint32_t firstIndex = 0,
                                 int32_t vertexOffset = 0,
                                 uint32_t firstInstance = 0) = 0;

        // Runs groupsX * groupsY * groupsZ workgroups of the bound compute pipeline (each of
        // ComputePipeline::GetWorkgroupSize invocations). Outside a render pass only.
        virtual void Dispatch(uint32_t groupsX, uint32_t groupsY = 1, uint32_t groupsZ = 1) = 0;

        template<typename T>
        void PushConstants(const T& data)
        {
            static_assert(sizeof(T) <= 128, "Push constants are limited to 128 bytes");
            PushConstants(&data, (uint32_t)sizeof(T));
        }
    };
}
