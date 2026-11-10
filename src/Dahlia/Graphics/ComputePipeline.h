#pragma once

#include <cstdint>
#include <vector>

#include <glm/vec3.hpp>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Utilities/Memory.h"

namespace DH
{
    class ShaderModule;
    class BindGroupLayout;

    // A compute shader plus its resource layout. Vulkan and Metal only: ComputePipeline::Create
    // throws on OpenGL (check GPULimits::supportsCompute).
    //   Vulkan: VkPipeline + VkPipelineLayout
    //   Metal:  MTLComputePipelineState
    //
    // Recorded with CommandList::BindPipeline + Dispatch outside render passes, either on the
    // frame's command list or inside GPUContext::SubmitCompute.
    struct DH_API ComputePipelineDesc
    {
        sRef<ShaderModule> computeShader; // ShaderStage::Compute

        // Index in this vector is the shader `set` number. Entries must include ShaderStage::Compute
        std::vector<sRef<BindGroupLayout>> bindGroupLayouts;
        // At most MAX_PUSH_CONSTANT_SIZE bytes
        uint32_t pushConstantSize = 0;
    };

    class DH_API ComputePipeline
    {
      public:
        virtual ~ComputePipeline() = default;

        [[nodiscard]] const ComputePipelineDesc& GetDesc() const { return mDesc; }
        // local_size_x/y/z of the compute shader. Dispatch counts are in workgroups of this size.
        [[nodiscard]] glm::uvec3 GetWorkgroupSize() const;

        static sRef<ComputePipeline> Create(const ComputePipelineDesc& desc);

      protected:
        // Validates the description against the shader's reflection (throws on hard errors, warns
        // about resources missing from the bind group layouts)
        explicit ComputePipeline(const ComputePipelineDesc& desc);

        ComputePipelineDesc mDesc;
    };
}
