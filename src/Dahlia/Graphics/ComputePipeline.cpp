#include <stdexcept>
#include <string>

#include "Dahlia/Graphics/ComputePipeline.h"
#include "Dahlia/Graphics/PipelineValidation.h"
#include "Dahlia/Graphics/ShaderModule.h"
#include "Dahlia/Platform/GPUContext.h"
#ifdef DH_VULKAN_ENABLED
#include "Dahlia/Platform/Vulkan/VulkanComputePipeline.h"
#endif
#ifdef DH_METAL_ENABLED
#include "Dahlia/Platform/Metal/MetalComputePipeline.h"
#endif

namespace DH
{
    ComputePipeline::ComputePipeline(const ComputePipelineDesc& desc)
      : mDesc(desc)
    {
        if (!mDesc.computeShader)
            throw std::invalid_argument("A compute pipeline needs a compute shader");
        if (mDesc.computeShader->GetStage() != ShaderStage::Compute)
            throw std::invalid_argument("ComputePipelineDesc::computeShader is not a compute shader");

        const glm::uvec3 size = GetWorkgroupSize();
        const uint32_t maxInvocations = GPUContext::Get()->GetLimits().maxComputeWorkgroupInvocations;
        if (maxInvocations != 0 && size.x * size.y * size.z > maxInvocations)
            throw std::invalid_argument("Compute shader workgroup size (" +
                                        std::to_string(size.x * size.y * size.z) +
                                        " invocations) exceeds the device limit of " +
                                        std::to_string(maxInvocations));

        ValidatePipelineLayout(
          *mDesc.computeShader, mDesc.bindGroupLayouts, mDesc.pushConstantSize, "ComputePipeline");
    }

    glm::uvec3 ComputePipeline::GetWorkgroupSize() const
    {
        return mDesc.computeShader->GetReflection().workgroupSize;
    }

    sRef<ComputePipeline> ComputePipeline::Create(const ComputePipelineDesc& desc)
    {
        switch (GPUContext::GetAPI())
        {
            case GraphicsAPI::OpenGL:
                ThrowComputeUnsupported();
#ifdef DH_VULKAN_ENABLED
            case GraphicsAPI::Vulkan:
                return make<VulkanComputePipeline>(desc);
#endif
#ifdef DH_METAL_ENABLED
            case GraphicsAPI::Metal:
                return make<MetalComputePipeline>(desc);
#endif
            default:
                throw std::runtime_error("ComputePipeline is not implemented for this graphics API yet");
        }
    }
}
