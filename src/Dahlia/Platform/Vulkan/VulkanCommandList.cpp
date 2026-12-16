#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

#include "Dahlia/Graphics/PipelineValidation.h"
#include "Dahlia/Platform/Vulkan/VulkanBindGroup.h"
#include "Dahlia/Platform/Vulkan/VulkanBuffer.h"
#include "Dahlia/Platform/Vulkan/VulkanCommandList.h"
#include "Dahlia/Platform/Vulkan/VulkanCommon.h"
#include "Dahlia/Platform/Vulkan/VulkanComputePipeline.h"
#include "Dahlia/Platform/Vulkan/VulkanContext.h"
#include "Dahlia/Platform/Vulkan/VulkanDisplay.h"
#include "Dahlia/Platform/Vulkan/VulkanFramebuffer.h"
#include "Dahlia/Platform/Vulkan/VulkanGraphicsPipeline.h"
#include "Dahlia/Platform/Vulkan/VulkanSwapChain.h"
#include "Dahlia/Platform/Vulkan/VulkanTexture.h"

namespace DH
{
    namespace
    {
        void RecordMemoryBarrier(VkCommandBuffer cmd,
                           VkPipelineStageFlags srcStages,
                           VkAccessFlags srcAccess,
                           VkPipelineStageFlags dstStages,
                           VkAccessFlags dstAccess)
        {
            VkMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            barrier.srcAccessMask = srcAccess;
            barrier.dstAccessMask = dstAccess;
            vkCmdPipelineBarrier(
              cmd, srcStages, dstStages, 0, 1, &barrier, 0, nullptr, 0, nullptr);
        }

        constexpr VkPipelineStageFlags GRAPHICS_RESOURCE_STAGES =
          VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }

    VulkanCommandList::VulkanCommandList(VulkanDisplay* display)
      : mDisplay(display)
    {
    }

    void VulkanCommandList::Begin(VkCommandBuffer cmd)
    {
        mCmd = cmd;
        mInPass = false;
        mPipeline = nullptr;
        mGraphics.Reset();
        mComputePipeline = nullptr;
        mCompute.Reset();
    }

    void VulkanCommandList::End()
    {
        if (mInPass)
            throw std::logic_error("Command list ended inside a render pass (missing EndRenderPass)");
    }

    VulkanCommandList::~VulkanCommandList()
    {
        if (!GPUContext::Exists())
            return;
        VkDevice device = GPUContext::Get<VulkanGPUContext>()->GetDevice();
        for (TimerFrame& frame : mTimerFrames)
            if (frame.pool != VK_NULL_HANDLE)
                vkDestroyQueryPool(device, frame.pool, nullptr);
    }

    void VulkanCommandList::BeginTiming(uint32_t frameIndex)
    {
        mTiming = nullptr;
        mOpenQuery = -1;
        if (frameIndex >= mTimerFrames.size())
            return;
        auto* ctx = GPUContext::Get<VulkanGPUContext>();
        VkDevice device = ctx->GetDevice();
        TimerFrame& frame = mTimerFrames[frameIndex];

        // This frame in flight's last results: its fence has been waited on, so they are ready
        if (frame.pending)
        {
            frame.pending = false;
            std::vector<uint64_t> values(frame.queries, 0);
            if (vkGetQueryPoolResults(device, frame.pool, 0, frame.queries, values.size() * sizeof(uint64_t),
                                      values.data(), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            {
                const double nanoseconds = ctx->GetTimestampPeriod();
                auto Milliseconds = [&](uint32_t start)
                {
                    return values[start + 1] >= values[start] ? (double)(values[start + 1] - values[start]) * nanoseconds / 1e6
                                                              : std::nan("");
                };
                GPUTimings timings;
                timings.frameMilliseconds = Milliseconds(0);
                for (size_t i = 0; i < frame.names.size(); i++)
                    timings.regions.emplace_back(frame.names[i], Milliseconds(2 + 2 * (uint32_t)i));
                ctx->PublishGPUTimings(std::move(timings));
            }
        }

        if (mDisplay == nullptr || !ctx->IsGPUTimingEnabled())
            return;
        if (frame.pool == VK_NULL_HANDLE)
        {
            VkQueryPoolCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            info.queryType = VK_QUERY_TYPE_TIMESTAMP;
            info.queryCount = TIMER_QUERIES;
            if (vkCreateQueryPool(device, &info, nullptr, &frame.pool) != VK_SUCCESS)
            {
                frame.pool = VK_NULL_HANDLE;
                return;
            }
        }
        vkCmdResetQueryPool(mCmd, frame.pool, 0, TIMER_QUERIES);
        vkCmdWriteTimestamp(mCmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, frame.pool, 0);
        frame.names.clear();
        frame.queries = 2;
        mTiming = &frame;
    }

    void VulkanCommandList::EndTiming()
    {
        if (mTiming == nullptr)
            return;
        EndTimer();
        vkCmdWriteTimestamp(mCmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, mTiming->pool, 1);
        mTiming->pending = true;
        mTiming = nullptr;
    }

    void VulkanCommandList::BeginTimer(const char* name)
    {
        AssertOutsidePass("BeginTimer");
        if (mTiming == nullptr)
            return;
        if (mOpenQuery >= 0)
            throw std::logic_error("BeginTimer called inside another timer region");
        if (mTiming->queries + 2 > TIMER_QUERIES)
            return;
        mOpenQuery = (int)mTiming->queries;
        mTiming->queries += 2;
        mTiming->names.emplace_back(name != nullptr ? name : "");
        vkCmdWriteTimestamp(mCmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, mTiming->pool, (uint32_t)mOpenQuery);
    }

    void VulkanCommandList::EndTimer()
    {
        AssertOutsidePass("EndTimer");
        if (mTiming == nullptr || mOpenQuery < 0)
            return;
        vkCmdWriteTimestamp(mCmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, mTiming->pool, (uint32_t)mOpenQuery + 1);
        mOpenQuery = -1;
    }

    void VulkanCommandList::AssertInPass(const char* command) const
    {
        if (!mInPass)
            throw std::logic_error(std::string(command) + " must be called inside a render pass");
    }

    void VulkanCommandList::AssertOutsidePass(const char* command) const
    {
        if (mInPass)
            throw std::logic_error(std::string(command) + " must be called outside a render pass");
    }

    void VulkanCommandList::BeginRenderPass(const RenderPassDesc& desc)
    {
        if (mInPass)
            throw std::logic_error("BeginRenderPass called inside another render pass");

        std::vector<VkRenderingAttachmentInfo> colourAttachments;
        VkRenderingAttachmentInfo depthAttachment{};
        depthAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        bool hasDepth = false, hasStencil = false;

        auto colourInfo = [&desc](VkImageView view, VkImageView resolveView = VK_NULL_HANDLE)
        {
            VkRenderingAttachmentInfo info{};
            info.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            info.imageView = view;
            info.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            if (resolveView != VK_NULL_HANDLE)
            {
                // Multisampled: averaged into the single sample image when the pass ends. The
                // samples are stored too so a later pass can LoadOp::Load them.
                info.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
                info.resolveImageView = resolveView;
                info.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            }
            info.loadOp = VK::ToLoadOp(desc.colourLoadOp);
            info.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            info.clearValue.color = { { desc.clearColour.r,
                                        desc.clearColour.g,
                                        desc.clearColour.b,
                                        desc.clearColour.a } };
            return info;
        };
        auto setDepth = [&](VulkanImage& image, VkImageView view, Format format, bool multisampled)
        {
            image.TransitionTo(mCmd, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
            depthAttachment.imageView = view;
            depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depthAttachment.loadOp = VK::ToLoadOp(desc.depthLoadOp);
            // Multisampled depth is not resolved and only lasts for the pass
            depthAttachment.storeOp = multisampled ? VK_ATTACHMENT_STORE_OP_DONT_CARE
                                                   : VK_ATTACHMENT_STORE_OP_STORE;
            depthAttachment.clearValue.depthStencil = { desc.clearDepth, desc.clearStencil };
            hasDepth = true;
            hasStencil = HasStencil(format);
        };

        mPassColourTargets.clear();
        if (desc.target != nullptr)
        {
            auto* framebuffer = static_cast<VulkanFramebuffer*>(desc.target);
            mTargetExtent = { (uint32_t)framebuffer->GetWidth(), (uint32_t)framebuffer->GetHeight() };
            mTargetSamples = framebuffer->GetSamples();
            const bool multisampled = framebuffer->IsMultisampled();
            for (const VulkanFramebuffer::Attachment& attachment : framebuffer->GetColourAttachments())
            {
                attachment.image->TransitionTo(mCmd, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                if (attachment.resolveImage != nullptr)
                {
                    // The resolve target is what gets sampled afterwards; the multisampled image
                    // stays in COLOR_ATTACHMENT_OPTIMAL
                    attachment.resolveImage->TransitionTo(mCmd, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                    mPassColourTargets.push_back(attachment.resolveImage);
                }
                else if (!multisampled)
                {
                    mPassColourTargets.push_back(attachment.image);
                }
                colourAttachments.push_back(colourInfo(attachment.view, attachment.resolveView));
            }
            if (const auto& depth = framebuffer->GetDepthAttachment())
                setDepth(*depth->image, depth->view, depth->format, multisampled);
        }
        else
        {
            if (mDisplay == nullptr)
                throw std::logic_error(
                  "This command list has no back buffer; render passes need a Framebuffer target");
            VulkanSwapChain& swapChain = mDisplay->GetSwapChain();
            const uint32_t image = mDisplay->GetCurrentImageIndex();
            mTargetExtent = swapChain.GetExtent();
            mTargetSamples = 1;

            VkImageLayout& layout = swapChain.ImageLayout(image);
            VK::TransitionImage(mCmd,
                                swapChain.GetImage(image),
                                VK_IMAGE_ASPECT_COLOR_BIT,
                                layout,
                                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colourAttachments.push_back(colourInfo(swapChain.GetView(image)));
            VulkanTexture2D& depth = swapChain.GetDepth();
            setDepth(depth, depth.GetAttachmentView(0, 0), depth.GetFormat(), false);
        }

        VkRenderingInfo renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        renderingInfo.renderArea = { { 0, 0 }, mTargetExtent };
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = (uint32_t)colourAttachments.size();
        renderingInfo.pColorAttachments = colourAttachments.data();
        renderingInfo.pDepthAttachment = hasDepth ? &depthAttachment : nullptr;
        renderingInfo.pStencilAttachment = hasStencil ? &depthAttachment : nullptr;
        vkCmdBeginRendering(mCmd, &renderingInfo);

        mInPass = true;
        mPipeline = nullptr;
        mGraphics.Reset();
        mComputePipeline = nullptr;
        mCompute.Reset();

        SetViewport({ 0.0f, 0.0f, (float)mTargetExtent.width, (float)mTargetExtent.height });
        SetScissor({ 0, 0, (int)mTargetExtent.width, (int)mTargetExtent.height });
    }

    void VulkanCommandList::EndRenderPass()
    {
        AssertInPass("EndRenderPass");
        vkCmdEndRendering(mCmd);
        mInPass = false;

        // Offscreen colour targets rest in SHADER_READ_ONLY so they can be sampled
        for (VulkanImage* image : mPassColourTargets)
            image->TransitionTo(mCmd, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        mPassColourTargets.clear();
    }

    void VulkanCommandList::SetViewport(const glm::vec4& viewport)
    {
        AssertInPass("SetViewport");
        // Negative height flips NDC so +y points up, matching OpenGL
        VkViewport vp{ viewport.x, viewport.y + viewport.w, viewport.z, -viewport.w, 0.0f, 1.0f };
        vkCmdSetViewport(mCmd, 0, 1, &vp);
    }

    void VulkanCommandList::SetScissor(const glm::ivec4& scissor)
    {
        AssertInPass("SetScissor");
        VkRect2D rect{ { scissor.x, scissor.y }, { (uint32_t)scissor.z, (uint32_t)scissor.w } };
        vkCmdSetScissor(mCmd, 0, 1, &rect);
    }

    void VulkanCommandList::BindPipeline(const GraphicsPipeline& pipeline)
    {
        AssertInPass("BindPipeline");
        const auto& vkPipeline = static_cast<const VulkanGraphicsPipeline&>(pipeline);
        if (mPipeline == &vkPipeline)
            return;
        ValidatePassSampleCount(vkPipeline.GetDesc(), mTargetSamples);

        mPipeline = &vkPipeline;
        vkCmdBindPipeline(mCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vkPipeline.GetPipeline());
        mGraphics.bindGroupsDirty = true;
        mGraphics.pushConstantsDirty = true;
    }

    void VulkanCommandList::BindPipeline(const ComputePipeline& pipeline)
    {
        AssertOutsidePass("BindPipeline(ComputePipeline)");
        const auto& vkPipeline = static_cast<const VulkanComputePipeline&>(pipeline);
        if (mComputePipeline == &vkPipeline)
            return;

        mComputePipeline = &vkPipeline;
        vkCmdBindPipeline(mCmd, VK_PIPELINE_BIND_POINT_COMPUTE, vkPipeline.GetPipeline());
        mCompute.bindGroupsDirty = true;
        mCompute.pushConstantsDirty = true;
    }

    void VulkanCommandList::BindVertexBuffer(uint32_t binding, const Buffer& buffer, size_t offset)
    {
        AssertInPass("BindVertexBuffer");
        const VkBuffer vkBuffer = static_cast<const VulkanBuffer&>(buffer).GetBuffer();
        const VkDeviceSize vkOffset = offset;
        vkCmdBindVertexBuffers(mCmd, binding, 1, &vkBuffer, &vkOffset);
    }

    void VulkanCommandList::BindIndexBuffer(const Buffer& buffer, IndexType type, size_t offset)
    {
        AssertInPass("BindIndexBuffer");
        vkCmdBindIndexBuffer(
          mCmd, static_cast<const VulkanBuffer&>(buffer).GetBuffer(), offset, VK::ToIndexType(type));
    }

    void VulkanCommandList::BindGroup(uint32_t set, const DH::BindGroup& group)
    {
        if (set >= MAX_BIND_GROUPS)
            throw std::out_of_range("Bind group set index out of range");
        // Inside a pass: graphics state. Outside: compute state.
        BoundState& state = mInPass ? mGraphics : mCompute;
        state.bindGroups[set] = &group;
        state.bindGroupsDirty = true;
    }

    void VulkanCommandList::PushConstants(const void* data, uint32_t size)
    {
        if (size > MAX_PUSH_CONSTANT_SIZE)
            throw std::out_of_range("Push constants exceed MAX_PUSH_CONSTANT_SIZE");
        // Applied at draw/dispatch time so it works before or after BindPipeline, as in OpenGL
        BoundState& state = mInPass ? mGraphics : mCompute;
        std::memcpy(state.pushConstantData.data(), data, size);
        state.pushConstantsDirty = true;
    }

    void VulkanCommandList::FlushBoundState(BoundState& state,
                                            VkPipelineBindPoint bindPoint,
                                            VkPipelineLayout layout,
                                            uint32_t setCount,
                                            uint32_t pushConstantSize,
                                            VkShaderStageFlags pushConstantStages)
    {
        if (state.bindGroupsDirty)
        {
            for (uint32_t set = 0; set < setCount; set++)
            {
                if (state.bindGroups[set] == nullptr)
                    continue;
                const VkDescriptorSet descriptorSet =
                  static_cast<const VulkanBindGroup*>(state.bindGroups[set])->GetSet();
                vkCmdBindDescriptorSets(mCmd, bindPoint, layout, set, 1, &descriptorSet, 0, nullptr);
            }
            state.bindGroupsDirty = false;
        }

        if (state.pushConstantsDirty && pushConstantSize > 0)
        {
            vkCmdPushConstants(
              mCmd, layout, pushConstantStages, 0, pushConstantSize, state.pushConstantData.data());
            state.pushConstantsDirty = false;
        }
    }

    void VulkanCommandList::FlushDrawState()
    {
        if (mPipeline == nullptr)
            throw std::logic_error("Draw called without a bound pipeline");

        const GraphicsPipelineDesc& desc = mPipeline->GetDesc();
        FlushBoundState(mGraphics,
                        VK_PIPELINE_BIND_POINT_GRAPHICS,
                        mPipeline->GetLayout(),
                        (uint32_t)desc.bindGroupLayouts.size(),
                        desc.pushConstantSize,
                        VulkanGraphicsPipeline::PUSH_CONSTANT_STAGES);
    }

    void VulkanCommandList::FlushComputeState()
    {
        if (mComputePipeline == nullptr)
            throw std::logic_error("Dispatch called without a bound compute pipeline");

        const ComputePipelineDesc& desc = mComputePipeline->GetDesc();
        FlushBoundState(mCompute,
                        VK_PIPELINE_BIND_POINT_COMPUTE,
                        mComputePipeline->GetLayout(),
                        (uint32_t)desc.bindGroupLayouts.size(),
                        desc.pushConstantSize,
                        VulkanComputePipeline::PUSH_CONSTANT_STAGES);
    }

    void VulkanCommandList::TransitionStorageImages(VkImageLayout layout)
    {
        const uint32_t setCount = (uint32_t)mComputePipeline->GetDesc().bindGroupLayouts.size();
        for (uint32_t set = 0; set < setCount; set++)
        {
            const DH::BindGroup* group = mCompute.bindGroups[set];
            if (group == nullptr)
                continue;
            const std::vector<BindGroupLayoutEntry>& layoutEntries = group->GetLayout()->GetEntries();
            for (const BindGroupEntry& entry : group->GetEntries())
            {
                for (const BindGroupLayoutEntry& layoutEntry : layoutEntries)
                {
                    if (layoutEntry.binding == entry.binding && IsStorageImageResource(layoutEntry.type))
                        AsVulkanImage(*entry.texture).TransitionTo(mCmd, layout);
                }
            }
        }
    }

    void VulkanCommandList::Dispatch(uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ)
    {
        AssertOutsidePass("Dispatch");
        FlushComputeState();
        // Layout transitions are full barriers (all commands), so they also order the images
        // against earlier and later reads/writes
        TransitionStorageImages(VK_IMAGE_LAYOUT_GENERAL);

        // Earlier draws may read (WAR) what this dispatch writes, and earlier dispatches may
        // have written what it reads or writes
        RecordMemoryBarrier(mCmd,
                      GRAPHICS_RESOURCE_STAGES | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_ACCESS_SHADER_WRITE_BIT,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

        vkCmdDispatch(mCmd, groupsX, groupsY, groupsZ);

        // Make the writes visible to later draws (as vertex/index/uniform/storage data), later
        // dispatches and Buffer::Read
        RecordMemoryBarrier(mCmd,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_ACCESS_SHADER_WRITE_BIT,
                      GRAPHICS_RESOURCE_STAGES | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                        VK_PIPELINE_STAGE_HOST_BIT,
                      VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT |
                        VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_SHADER_READ_BIT |
                        VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT);

        TransitionStorageImages(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    void VulkanCommandList::Draw(uint32_t vertexCount,
                                 uint32_t instanceCount,
                                 uint32_t firstVertex,
                                 uint32_t firstInstance)
    {
        AssertInPass("Draw");
        FlushDrawState();
        vkCmdDraw(mCmd, vertexCount, instanceCount, firstVertex, firstInstance);
    }

    void VulkanCommandList::DrawIndexed(uint32_t indexCount,
                                        uint32_t instanceCount,
                                        uint32_t firstIndex,
                                        int32_t vertexOffset,
                                        uint32_t firstInstance)
    {
        AssertInPass("DrawIndexed");
        FlushDrawState();
        vkCmdDrawIndexed(mCmd, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
    }
}
