#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/CommandList.h"
#include "Dahlia/Graphics/GraphicsPipeline.h"

namespace DH
{
    class VulkanComputePipeline;
    class VulkanDisplay;
    class VulkanGraphicsPipeline;
    class VulkanImage;

    // Records into the display's per-frame command buffer using dynamic rendering.
    //
    // OpenGL conventions: the viewport is flipped (negative height) so NDC +y points up, and
    // viewport/scissor rectangles are given with a top left origin like every backend.
    //
    // Compute: every Dispatch is preceded by a barrier that waits for earlier draws/dispatches and
    // followed by one that makes its writes visible to later vertex input, shaders and the host.
    // Storage images are moved to GENERAL for the dispatch and back to SHADER_READ_ONLY_OPTIMAL
    // after it, so they can be sampled (or rebound as storage) by anything recorded later. A
    // texture must not be bound as both a storage image and a sampled texture in one dispatch.
    class DH_API VulkanCommandList : public CommandList
    {
      public:
        // `display` is null for command lists without a back buffer (GPUContext::SubmitCompute)
        explicit VulkanCommandList(VulkanDisplay* display);
        ~VulkanCommandList() override;

        // Called by the display when a frame starts
        void Begin(VkCommandBuffer cmd);
        // Called before the command buffer is ended. Throws if a render pass is still open.
        void End();
        [[nodiscard]] VkCommandBuffer GetCommandBuffer() const { return mCmd; }
        // GPU timing, by the display: after Begin, with the frame in flight's index once its fence
        // has been waited on (publishing that frame's last results), and before the command buffer
        // is ended
        void BeginTiming(uint32_t frame);
        void EndTiming();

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

        void BeginTimer(const char* name) override;
        void EndTimer() override;

        using CommandList::PushConstants;

      private:
        // Bind groups and push constants for one bind point
        struct BoundState
        {
            std::array<const DH::BindGroup*, MAX_BIND_GROUPS> bindGroups{};
            bool bindGroupsDirty = false;
            std::array<uint8_t, MAX_PUSH_CONSTANT_SIZE> pushConstantData{};
            bool pushConstantsDirty = false;

            void Reset()
            {
                bindGroups.fill(nullptr);
                bindGroupsDirty = false;
                pushConstantsDirty = false;
            }
        };

        void FlushDrawState();
        void FlushComputeState();
        // Moves every storage image in the bound compute bind groups to `layout`
        void TransitionStorageImages(VkImageLayout layout);
        void FlushBoundState(BoundState& state,
                             VkPipelineBindPoint bindPoint,
                             VkPipelineLayout layout,
                             uint32_t setCount,
                             uint32_t pushConstantSize,
                             VkShaderStageFlags pushConstantStages);
        void AssertInPass(const char* command) const;
        void AssertOutsidePass(const char* command) const;

        VulkanDisplay* mDisplay = nullptr;
        VkCommandBuffer mCmd = VK_NULL_HANDLE;

        bool mInPass = false;
        VkExtent2D mTargetExtent{};
        uint32_t mTargetSamples = 1;
        std::vector<VulkanImage*> mPassColourTargets; // Offscreen targets to make sampleable

        const VulkanGraphicsPipeline* mPipeline = nullptr;
        BoundState mGraphics;

        const VulkanComputePipeline* mComputePipeline = nullptr;
        BoundState mCompute;

        // GPU timing: a timestamp query pool per frame in flight. Queries 0 and 1 time the frame,
        // then a pair for each region.
        static constexpr uint32_t MAX_TIMERS = 64;
        static constexpr uint32_t TIMER_QUERIES = 2 + 2 * MAX_TIMERS;
        struct TimerFrame
        {
            VkQueryPool pool = VK_NULL_HANDLE;
            std::vector<std::string> names;
            uint32_t queries = 0;
            bool pending = false; // Recorded, and not yet read back
        };
        std::array<TimerFrame, 4> mTimerFrames;
        TimerFrame* mTiming = nullptr; // The frame being timed, if it is
        int mOpenQuery = -1;
    };
}
