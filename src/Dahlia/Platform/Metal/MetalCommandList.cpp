#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

#include <Metal/Metal.hpp>

#include "Dahlia/Graphics/BindGroup.h"
#include "Dahlia/Graphics/PipelineValidation.h"
#include "Dahlia/Platform/Metal/MetalBuffer.h"
#include "Dahlia/Platform/Metal/MetalCommandList.h"
#include "Dahlia/Platform/Metal/MetalCommon.h"
#include "Dahlia/Platform/Metal/MetalComputePipeline.h"
#include "Dahlia/Platform/Metal/MetalFramebuffer.h"
#include "Dahlia/Platform/Metal/MetalGraphicsPipeline.h"
#include "Dahlia/Platform/Metal/MetalShaderModule.h"
#include "Dahlia/Platform/Metal/MetalTexture.h"

namespace DH
{
    void MetalCommandList::Begin(MTL::CommandBuffer* commandBuffer,
                                 MTL::Texture* backBuffer,
                                 MTL::Texture* backDepth)
    {
        mCommandBuffer = commandBuffer;
        mBackBuffer = backBuffer;
        mBackDepth = backDepth;
        mEncoder = nullptr;
        mComputeEncoder = nullptr;
        mComputePipeline = nullptr;
        mComputeBindGroups.fill(nullptr);
        mComputeBindGroupsDirty = false;
        mComputePushConstantsDirty = false;
    }

    void MetalCommandList::Finish()
    {
        if (mEncoder != nullptr)
            throw std::logic_error("Command list finished inside a render pass (missing EndRenderPass)");
        EndComputeEncoder();
    }

    void MetalCommandList::EndComputeEncoder()
    {
        if (mComputeEncoder == nullptr)
            return;
        mComputeEncoder->endEncoding();
        mComputeEncoder = nullptr;
        // A new encoder starts with an empty argument table: rebind everything on the next dispatch
        mComputePipelineDirty = true;
        mComputeBindGroupsDirty = true;
        mComputePushConstantsDirty = true;
    }

    void MetalCommandList::AssertInPass(const char* command) const
    {
        if (mEncoder == nullptr)
            throw std::logic_error(std::string(command) + " must be called inside a render pass");
    }

    void MetalCommandList::AssertOutsidePass(const char* command) const
    {
        if (mEncoder != nullptr)
            throw std::logic_error(std::string(command) + " must be called outside a render pass");
    }

    void MetalCommandList::BeginRenderPass(const RenderPassDesc& desc)
    {
        if (mEncoder != nullptr)
            throw std::logic_error("BeginRenderPass called inside another render pass");
        if (desc.target == nullptr && mBackBuffer == nullptr)
            throw std::logic_error(
              "This command list has no back buffer; render passes need a Framebuffer target");

        EndComputeEncoder();
        mComputePipeline = nullptr;
        mComputeBindGroups.fill(nullptr);
        mComputeBindGroupsDirty = false;
        mComputePushConstantsDirty = false;

        // Autoreleased; lives until the frame's autorelease pool is drained
        mPassDesc = MTL::RenderPassDescriptor::renderPassDescriptor();

        auto setColour = [&](uint32_t index, MTL::Texture* texture, uint32_t level, uint32_t depthPlane)
        {
            MTL::RenderPassColorAttachmentDescriptor* colour = mPassDesc->colorAttachments()->object(index);
            colour->setTexture(texture);
            colour->setLevel(level);
            colour->setDepthPlane(depthPlane);
            colour->setLoadAction(MTLConv::ToLoadAction(desc.colourLoadOp));
            colour->setStoreAction(MTL::StoreActionStore);
            colour->setClearColor(MTL::ClearColor::Make(
              desc.clearColour.r, desc.clearColour.g, desc.clearColour.b, desc.clearColour.a));
            return colour;
        };
        auto setDepth = [&](MTL::Texture* texture, bool stencil, uint32_t level, bool multisampled)
        {
            // Multisampled depth is not resolved and only lasts for the pass
            const MTL::StoreAction store = multisampled ? MTL::StoreActionDontCare : MTL::StoreActionStore;
            MTL::RenderPassDepthAttachmentDescriptor* depth = mPassDesc->depthAttachment();
            depth->setTexture(texture);
            depth->setLevel(level);
            depth->setLoadAction(MTLConv::ToLoadAction(desc.depthLoadOp));
            depth->setStoreAction(store);
            depth->setClearDepth(desc.clearDepth);
            if (stencil)
            {
                MTL::RenderPassStencilAttachmentDescriptor* st = mPassDesc->stencilAttachment();
                st->setTexture(texture);
                st->setLevel(level);
                st->setLoadAction(MTLConv::ToLoadAction(desc.depthLoadOp));
                st->setStoreAction(store);
                st->setClearStencil(desc.clearStencil);
            }
        };

        if (desc.target != nullptr)
        {
            auto* framebuffer = static_cast<MetalFramebuffer*>(desc.target);
            mTargetWidth = (uint32_t)framebuffer->GetWidth();
            mTargetHeight = (uint32_t)framebuffer->GetHeight();
            mTargetSamples = framebuffer->GetSamples();
            uint32_t index = 0;
            for (const MetalFramebuffer::Attachment& colour : framebuffer->GetColourAttachments())
            {
                MTL::RenderPassColorAttachmentDescriptor* attachment =
                  setColour(index++, colour.texture, colour.level, colour.depthPlane);
                if (colour.resolveTexture != nullptr)
                {
                    // Keep the samples too, so a later pass can LoadOp::Load them
                    attachment->setResolveTexture(colour.resolveTexture);
                    attachment->setResolveLevel(colour.resolveLevel);
                    attachment->setResolveDepthPlane(colour.resolveDepthPlane);
                    attachment->setStoreAction(MTL::StoreActionStoreAndMultisampleResolve);
                }
            }
            if (const auto& depth = framebuffer->GetDepthAttachment())
                setDepth(depth->texture, HasStencil(depth->format), depth->level, framebuffer->IsMultisampled());
        }
        else
        {
            mTargetWidth = (uint32_t)mBackBuffer->width();
            mTargetHeight = (uint32_t)mBackBuffer->height();
            mTargetSamples = 1;
            setColour(0, mBackBuffer, 0, 0);
            setDepth(mBackDepth, false, 0, false);
        }

        mEncoder = mCommandBuffer->renderCommandEncoder(mPassDesc);
        mPipeline = nullptr;
        mIndexBuffer = nullptr;
        mBindGroups.fill(nullptr);
        mBindGroupsDirty = false;

        SetViewport({ 0.0f, 0.0f, (float)mTargetWidth, (float)mTargetHeight });
        SetScissor({ 0, 0, (int)mTargetWidth, (int)mTargetHeight });
    }

    void MetalCommandList::EndRenderPass()
    {
        AssertInPass("EndRenderPass");
        mEncoder->endEncoding();
        mEncoder = nullptr;
    }

    void MetalCommandList::SetViewport(const glm::vec4& viewport)
    {
        AssertInPass("SetViewport");
        // Metal viewports already use a top left origin
        mEncoder->setViewport(MTL::Viewport{ viewport.x, viewport.y, viewport.z, viewport.w, 0.0, 1.0 });
    }

    void MetalCommandList::SetScissor(const glm::ivec4& scissor)
    {
        AssertInPass("SetScissor");
        mEncoder->setScissorRect(
          MTL::ScissorRect{ (NS::UInteger)scissor.x, (NS::UInteger)scissor.y, (NS::UInteger)scissor.z, (NS::UInteger)scissor.w });
    }

    void MetalCommandList::BindPipeline(const GraphicsPipeline& pipeline)
    {
        AssertInPass("BindPipeline");
        const auto& mtlPipeline = static_cast<const MetalGraphicsPipeline&>(pipeline);
        if (mPipeline == &mtlPipeline)
            return;
        ValidatePassSampleCount(mtlPipeline.GetDesc(), mTargetSamples);

        mPipeline = &mtlPipeline;
        const GraphicsPipelineDesc& desc = mtlPipeline.GetDesc();
        mEncoder->setRenderPipelineState(mtlPipeline.GetPipelineState());
        mEncoder->setDepthStencilState(mtlPipeline.GetDepthStencilState());
        mEncoder->setCullMode(MTLConv::ToCullMode(desc.raster.cullMode));
        mEncoder->setFrontFacingWinding(MTLConv::ToWinding(desc.raster.frontFace));
        mEncoder->setTriangleFillMode(mtlPipeline.GetEffectivePolygonMode() == PolygonMode::Lines
                                        ? MTL::TriangleFillModeLines
                                        : MTL::TriangleFillModeFill);
        mBindGroupsDirty = true;
        mPushConstantsDirty = true;
    }

    void MetalCommandList::BindVertexBuffer(uint32_t binding, const Buffer& buffer, size_t offset)
    {
        AssertInPass("BindVertexBuffer");
        mEncoder->setVertexBuffer(static_cast<const MetalBuffer&>(buffer).UseMetalBuffer(),
                                  offset,
                                  MetalShaderModule::VERTEX_BUFFER_BASE + binding);
    }

    void MetalCommandList::BindIndexBuffer(const Buffer& buffer, IndexType type, size_t offset)
    {
        AssertInPass("BindIndexBuffer");
        mIndexBuffer = static_cast<const MetalBuffer&>(buffer).UseMetalBuffer();
        mIndexType = type;
        mIndexOffset = offset;
    }

    void MetalCommandList::BindPipeline(const ComputePipeline& pipeline)
    {
        AssertOutsidePass("BindPipeline(ComputePipeline)");
        const auto& mtlPipeline = static_cast<const MetalComputePipeline&>(pipeline);
        if (mComputePipeline == &mtlPipeline)
            return;

        mComputePipeline = &mtlPipeline;
        mComputePipelineDirty = true;
        mComputeBindGroupsDirty = true;
        mComputePushConstantsDirty = true;
    }

    void MetalCommandList::BindGroup(uint32_t set, const DH::BindGroup& group)
    {
        if (set >= MAX_BIND_GROUPS)
            throw std::out_of_range("Bind group set index out of range");
        // Inside a pass: graphics state. Outside: compute state.
        if (mEncoder != nullptr)
        {
            mBindGroups[set] = &group;
            mBindGroupsDirty = true;
        }
        else
        {
            mComputeBindGroups[set] = &group;
            mComputeBindGroupsDirty = true;
        }
    }

    void MetalCommandList::PushConstants(const void* data, uint32_t size)
    {
        if (size > MAX_PUSH_CONSTANT_SIZE)
            throw std::out_of_range("Push constants exceed MAX_PUSH_CONSTANT_SIZE");
        if (mEncoder != nullptr)
        {
            std::memcpy(mPushConstantData.data(), data, size);
            mPushConstantsDirty = true;
        }
        else
        {
            std::memcpy(mComputePushConstantData.data(), data, size);
            mComputePushConstantsDirty = true;
        }
    }

    void MetalCommandList::FlushDrawState()
    {
        if (mPipeline == nullptr)
            throw std::logic_error("Draw called without a bound pipeline");

        const MetalShaderModule& vertex = mPipeline->GetVertexModule();
        const MetalShaderModule& fragment = mPipeline->GetFragmentModule();

        if (mBindGroupsDirty)
        {
            for (uint32_t set = 0; set < MAX_BIND_GROUPS; set++)
            {
                const DH::BindGroup* group = mBindGroups[set];
                if (group == nullptr)
                    continue;

                for (const BindGroupEntry& entry : group->GetEntries())
                {
                    for (const MetalShaderModule* module : { &vertex, &fragment })
                    {
                        const MetalShaderModule::ArgumentSlot* slot = module->FindSlot(set, entry.binding);
                        if (slot == nullptr)
                            continue;
                        const bool isVertex = module == &vertex;

                        if (IsBufferResource(slot->type) && entry.buffer)
                        {
                            MTL::Buffer* buffer = static_cast<const MetalBuffer&>(*entry.buffer).UseMetalBuffer();
                            if (isVertex)
                                mEncoder->setVertexBuffer(buffer, entry.offset, slot->index);
                            else
                                mEncoder->setFragmentBuffer(buffer, entry.offset, slot->index);
                        }
                        else if (IsTextureResource(slot->type) && entry.texture)
                        {
                            MTL::Texture* texture = AsMetalTexture(*entry.texture).GetMetalTexture();
                            MTL::SamplerState* sampler =
                              static_cast<const MetalSampler&>(*entry.sampler).GetSamplerState();
                            if (isVertex)
                            {
                                mEncoder->setVertexTexture(texture, slot->index);
                                mEncoder->setVertexSamplerState(sampler, slot->index);
                            }
                            else
                            {
                                mEncoder->setFragmentTexture(texture, slot->index);
                                mEncoder->setFragmentSamplerState(sampler, slot->index);
                            }
                        }
                    }
                }
            }
            mBindGroupsDirty = false;
        }

        // MSL pads the push constant struct to its alignment (16 bytes once it holds a vec4/mat4),
        // so e.g. a 68 byte {mat4, float} block is 80 bytes in MSL. Upload the padded size; the
        // shadow copy is MAX_PUSH_CONSTANT_SIZE bytes, so this never reads past it.
        const uint32_t pushSize =
          std::min((mPipeline->GetDesc().pushConstantSize + 15u) & ~15u, MAX_PUSH_CONSTANT_SIZE);
        if (mPushConstantsDirty && pushSize > 0)
        {
            if (vertex.UsesPushConstants())
                mEncoder->setVertexBytes(mPushConstantData.data(), pushSize, MetalShaderModule::PUSH_CONSTANT_BUFFER_INDEX);
            if (fragment.UsesPushConstants())
                mEncoder->setFragmentBytes(mPushConstantData.data(), pushSize, MetalShaderModule::PUSH_CONSTANT_BUFFER_INDEX);
            mPushConstantsDirty = false;
        }
    }

    void MetalCommandList::Draw(uint32_t vertexCount,
                                uint32_t instanceCount,
                                uint32_t firstVertex,
                                uint32_t firstInstance)
    {
        AssertInPass("Draw");
        FlushDrawState();
        mEncoder->drawPrimitives(MTLConv::ToPrimitiveType(mPipeline->GetDesc().topology),
                                 firstVertex,
                                 vertexCount,
                                 instanceCount,
                                 firstInstance);
    }

    void MetalCommandList::DrawIndexed(uint32_t indexCount,
                                       uint32_t instanceCount,
                                       uint32_t firstIndex,
                                       int32_t vertexOffset,
                                       uint32_t firstInstance)
    {
        AssertInPass("DrawIndexed");
        if (mIndexBuffer == nullptr)
            throw std::logic_error("DrawIndexed called without a bound index buffer");
        FlushDrawState();

        const size_t indexSize = mIndexType == IndexType::UInt16 ? 2 : 4;
        mEncoder->drawIndexedPrimitives(MTLConv::ToPrimitiveType(mPipeline->GetDesc().topology),
                                        indexCount,
                                        mIndexType == IndexType::UInt16 ? MTL::IndexTypeUInt16 : MTL::IndexTypeUInt32,
                                        mIndexBuffer,
                                        mIndexOffset + firstIndex * indexSize,
                                        instanceCount,
                                        vertexOffset,
                                        firstInstance);
    }

    void MetalCommandList::FlushComputeState()
    {
        if (mComputePipeline == nullptr)
            throw std::logic_error("Dispatch called without a bound compute pipeline");

        const MetalShaderModule& module = mComputePipeline->GetComputeModule();

        if (mComputePipelineDirty)
        {
            mComputeEncoder->setComputePipelineState(mComputePipeline->GetPipelineState());
            mComputePipelineDirty = false;
        }

        if (mComputeBindGroupsDirty)
        {
            for (uint32_t set = 0; set < MAX_BIND_GROUPS; set++)
            {
                const DH::BindGroup* group = mComputeBindGroups[set];
                if (group == nullptr)
                    continue;

                for (const BindGroupEntry& entry : group->GetEntries())
                {
                    const MetalShaderModule::ArgumentSlot* slot = module.FindSlot(set, entry.binding);
                    if (slot == nullptr)
                        continue;

                    if (IsBufferResource(slot->type) && entry.buffer)
                    {
                        mComputeEncoder->setBuffer(
                          static_cast<const MetalBuffer&>(*entry.buffer).UseMetalBuffer(),
                          entry.offset,
                          slot->index);
                    }
                    else if (IsStorageImageResource(slot->type) && entry.texture)
                    {
                        mComputeEncoder->setTexture(
                          AsMetalTexture(*entry.texture).GetMipView(entry.mipLevel), slot->index);
                    }
                    else if (IsTextureResource(slot->type) && entry.texture)
                    {
                        mComputeEncoder->setTexture(AsMetalTexture(*entry.texture).GetMetalTexture(),
                                                    slot->index);
                        mComputeEncoder->setSamplerState(
                          static_cast<const MetalSampler&>(*entry.sampler).GetSamplerState(),
                          slot->index);
                    }
                }
            }
            mComputeBindGroupsDirty = false;
        }

        // Padded to the MSL struct alignment, as in FlushDrawState
        const uint32_t pushSize =
          std::min((mComputePipeline->GetDesc().pushConstantSize + 15u) & ~15u, MAX_PUSH_CONSTANT_SIZE);
        if (mComputePushConstantsDirty && pushSize > 0 && module.UsesPushConstants())
        {
            mComputeEncoder->setBytes(mComputePushConstantData.data(),
                                      pushSize,
                                      MetalShaderModule::PUSH_CONSTANT_BUFFER_INDEX);
            mComputePushConstantsDirty = false;
        }
    }

    void MetalCommandList::Dispatch(uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ)
    {
        AssertOutsidePass("Dispatch");
        if (mComputePipeline == nullptr)
            throw std::logic_error("Dispatch called without a bound compute pipeline");

        if (mComputeEncoder == nullptr)
        {
            mComputeEncoder = mCommandBuffer->computeCommandEncoder();
            mComputePipelineDirty = true;
            mComputeBindGroupsDirty = true;
            mComputePushConstantsDirty = true;
        }
        FlushComputeState();

        const glm::uvec3 size = mComputePipeline->GetWorkgroupSize();
        mComputeEncoder->dispatchThreadgroups(MTL::Size::Make(groupsX, groupsY, groupsZ),
                                              MTL::Size::Make(size.x, size.y, size.z));
    }
}
