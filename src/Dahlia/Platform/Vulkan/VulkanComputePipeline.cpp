#include "Dahlia/Platform/Vulkan/VulkanBindGroup.h"
#include "Dahlia/Platform/Vulkan/VulkanCommon.h"
#include "Dahlia/Platform/Vulkan/VulkanComputePipeline.h"
#include "Dahlia/Platform/Vulkan/VulkanContext.h"
#include "Dahlia/Platform/Vulkan/VulkanShaderModule.h"

namespace DH
{
    VulkanComputePipeline::VulkanComputePipeline(const ComputePipelineDesc& desc)
      : ComputePipeline(desc)
    {
        auto* ctx = GPUContext::Get<VulkanGPUContext>();

        mLayout = CreateVulkanPipelineLayout(
          mDesc.bindGroupLayouts, mDesc.pushConstantSize, PUSH_CONSTANT_STAGES);

        VkComputePipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        info.stage.module = static_cast<const VulkanShaderModule&>(*mDesc.computeShader).GetModule();
        info.stage.pName = "main";
        info.layout = mLayout;

        const VkResult result =
          vkCreateComputePipelines(ctx->GetDevice(), VK_NULL_HANDLE, 1, &info, nullptr, &mPipeline);
        if (result != VK_SUCCESS)
        {
            vkDestroyPipelineLayout(ctx->GetDevice(), mLayout, nullptr);
            DH_VK_CHECK(result, "vkCreateComputePipelines");
        }
    }

    VulkanComputePipeline::~VulkanComputePipeline()
    {
        auto* ctx = GPUContext::Get<VulkanGPUContext>();
        ctx->DeferDestroy(
          [device = ctx->GetDevice(), pipeline = mPipeline, layout = mLayout]()
          {
              vkDestroyPipeline(device, pipeline, nullptr);
              vkDestroyPipelineLayout(device, layout, nullptr);
          });
    }
}
