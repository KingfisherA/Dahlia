#pragma once

#if !defined(__APPLE__)
#error "The Metal backend is Apple only; build with DH_ENABLE_METAL=OFF"
#endif

#include <array>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/CommandList.h"
#include "Dahlia/Graphics/GraphicsPipeline.h"

namespace MTL
{
    class Buffer;
    class CommandBuffer;
    class ComputeCommandEncoder;
    class RenderCommandEncoder;
    class RenderPassDescriptor;
    class Texture;
}

namespace DH
{
    class MetalComputePipeline;
    class MetalGraphicsPipeline;

    // One MTLRenderCommandEncoder per render pass on the frame's command buffer. Bind groups and
    // push constants are applied at draw time using each shader stage's argument table layout.
    //
    // Compute: dispatches between render passes share one MTLComputeCommandEncoder, created on
    // the first dispatch and ended by the next BeginRenderPass or Finish. Metal tracks hazards on
    // (non-heap) resources between and within encoders, so no explicit barriers are needed.
    class DH_API MetalCommandList : public CommandList
    {
      public:
        // Called by the display when a frame starts. backBuffer/backDepth are null for command
        // lists without a back buffer (GPUContext::SubmitCompute).
        void Begin(MTL::CommandBuffer* commandBuffer, MTL::Texture* backBuffer, MTL::Texture* backDepth);
        // Ends any open compute encoder. Call before committing the command buffer. Throws if a
        // render pass is still open.
        void Finish();

        [[nodiscard]] MTL::CommandBuffer* GetCommandBuffer() const { return mCommandBuffer; }
        [[nodiscard]] MTL::RenderCommandEncoder* GetEncoder() const { return mEncoder; }
        [[nodiscard]] MTL::RenderPassDescriptor* GetRenderPassDescriptor() const { return mPassDesc; }

        void BeginRenderPass(const RenderPassDesc& desc) override;
        void EndRenderPass() override;

        void SetViewport(const glm::vec4& viewport) override;
        void SetScissor(const glm::ivec4& scissor) override;

        void BindPipeline(const GraphicsPipeline& pipeline) override;
        void BindPipeline(const ComputePipeline& pipeline) override;
        void BindVertexBuffer(uint32_t binding, const Buffer& buffer, size_t offset = 0) override;
        void BindIndexBuffer(const Buffer& buffer, IndexType type, size_t offset = 0) override;
        void BindGroup(uint32_t set, const DH::BindGroup& group) override;
        void PushConstants(const void* data, uint32_t size) override;

        void Draw(uint32_t vertexCount,
                  uint32_t instanceCount = 1,
                  uint32_t firstVertex = 0,
                  uint32_t firstInstance = 0) override;
        void DrawIndexed(uint32_t indexCount,
                         uint32_t instanceCount = 1,
                         uint32_t firstIndex = 0,
                         int32_t vertexOffset = 0,
                         uint32_t firstInstance = 0) override;
        void Dispatch(uint32_t groupsX, uint32_t groupsY = 1, uint32_t groupsZ = 1) override;

        using CommandList::PushConstants;

      private:
        void FlushDrawState();
        void FlushComputeState();
        void EndComputeEncoder();
        void AssertInPass(const char* command) const;
        void AssertOutsidePass(const char* command) const;

        MTL::CommandBuffer* mCommandBuffer = nullptr;
        MTL::Texture* mBackBuffer = nullptr;
        MTL::Texture* mBackDepth = nullptr;

        MTL::RenderPassDescriptor* mPassDesc = nullptr;
        MTL::RenderCommandEncoder* mEncoder = nullptr;
        uint32_t mTargetWidth = 0, mTargetHeight = 0;
        uint32_t mTargetSamples = 1;

        const MetalGraphicsPipeline* mPipeline = nullptr;
        MTL::Buffer* mIndexBuffer = nullptr;
        size_t mIndexOffset = 0;
        IndexType mIndexType = IndexType::UInt32;

        std::array<const DH::BindGroup*, MAX_BIND_GROUPS> mBindGroups{};
        bool mBindGroupsDirty = false;
        std::array<uint8_t, MAX_PUSH_CONSTANT_SIZE> mPushConstantData{};
        bool mPushConstantsDirty = false;

        MTL::ComputeCommandEncoder* mComputeEncoder = nullptr;
        const MetalComputePipeline* mComputePipeline = nullptr;
        bool mComputePipelineDirty = false;
        std::array<const DH::BindGroup*, MAX_BIND_GROUPS> mComputeBindGroups{};
        bool mComputeBindGroupsDirty = false;
        std::array<uint8_t, MAX_PUSH_CONSTANT_SIZE> mComputePushConstantData{};
        bool mComputePushConstantsDirty = false;
    };
}
