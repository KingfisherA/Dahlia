#pragma once

#include <vulkan/vulkan.h>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/ComputePipeline.h"

namespace DH
{
    class DH_API VulkanComputePipeline : public ComputePipeline
    {
      public:
        explicit VulkanComputePipeline(const ComputePipelineDesc& desc);
        VulkanComputePipeline(const VulkanComputePipeline&) = delete;
        ~VulkanComputePipeline() override;

        [[nodiscard]] VkPipeline GetPipeline() const { return mPipeline; }
        [[nodiscard]] VkPipelineLayout GetLayout() const { return mLayout; }

        static constexpr VkShaderStageFlags PUSH_CONSTANT_STAGES = VK_SHADER_STAGE_COMPUTE_BIT;

      private:
        VkPipelineLayout mLayout = VK_NULL_HANDLE;
        VkPipeline mPipeline = VK_NULL_HANDLE;
    };
}
