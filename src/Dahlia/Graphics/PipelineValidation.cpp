#include <algorithm>
#include <stdexcept>
#include <string>

#include "Dahlia/Graphics/BindGroup.h"
#include "Dahlia/Graphics/GraphicsPipeline.h"
#include "Dahlia/Graphics/PipelineValidation.h"
#include "Dahlia/Utilities/Assert.h"

namespace DH
{
    void ValidatePipelineLayout(const ShaderModule& module,
                                const std::vector<sRef<BindGroupLayout>>& bindGroupLayouts,
                                uint32_t pushConstantSize,
                                const char* owner)
    {
        if (pushConstantSize > MAX_PUSH_CONSTANT_SIZE)
            throw std::invalid_argument("pushConstantSize exceeds MAX_PUSH_CONSTANT_SIZE");
        if (bindGroupLayouts.size() > MAX_BIND_GROUPS)
            throw std::invalid_argument("Too many bind group layouts");

        const ShaderReflection& reflection = module.GetReflection();

        if (reflection.pushConstantSize > pushConstantSize)
        {
            DH_WARN(DH::Pipeline,
                    owner << ": shader push constant block (" << reflection.pushConstantSize
                          << " bytes) is larger than the pipeline's pushConstantSize ("
                          << pushConstantSize << " bytes)");
        }

        for (const ShaderResource& resource : reflection.resources)
        {
            const BindGroupLayout* layout = resource.set < bindGroupLayouts.size()
                                              ? bindGroupLayouts[resource.set].get()
                                              : nullptr;

            const bool declared =
              layout != nullptr &&
              std::any_of(layout->GetEntries().begin(),
                          layout->GetEntries().end(),
                          [&resource](const BindGroupLayoutEntry& entry)
                          { return entry.binding == resource.binding && entry.type == resource.type; });

            if (!declared)
            {
                DH_WARN(DH::Pipeline,
                        owner << ": shader resource '" << resource.name << "' (set " << resource.set
                              << ", binding " << resource.binding
                              << ") is not declared in the pipeline's bind group layouts");
            }
        }
    }

    void ValidatePassSampleCount(const GraphicsPipelineDesc& desc, uint32_t passSamples)
    {
        const uint32_t pipelineSamples = std::max<uint32_t>(desc.targetLayout.samples, 1);
        if (pipelineSamples != passSamples)
            throw std::logic_error("BindPipeline: the pipeline was created for " +
                                   std::to_string(pipelineSamples) +
                                   " sample(s) but the render pass target has " +
                                   std::to_string(passSamples) +
                                   ". Create it with the target framebuffer's GetLayout().");
    }
}
