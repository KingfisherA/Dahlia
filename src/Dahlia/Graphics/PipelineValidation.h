#pragma once

// Internal: checks shared by GraphicsPipeline and ComputePipeline. Not part of the public API.

#include <cstdint>
#include <vector>

#include "Dahlia/Graphics/ShaderModule.h"
#include "Dahlia/Utilities/Memory.h"

namespace DH
{
    class BindGroupLayout;

    // Throws if the push constant size or bind group count exceed the engine limits. Warns about
    // shader push constant blocks larger than `pushConstantSize` and about shader resources that
    // are not declared (with a matching type) in `bindGroupLayouts`. `owner` names the pipeline
    // type in messages.
    void ValidatePipelineLayout(const ShaderModule& module,
                                const std::vector<sRef<BindGroupLayout>>& bindGroupLayouts,
                                uint32_t pushConstantSize,
                                const char* owner);

    struct GraphicsPipelineDesc;

    // Throws if a pipeline is bound in a render pass whose target has a different sample count
    // than the pipeline's targetLayout (the back buffer has 1 sample)
    void ValidatePassSampleCount(const GraphicsPipelineDesc& desc, uint32_t passSamples);
}
