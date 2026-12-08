#pragma once

#if !defined(__APPLE__)
#error "The Metal backend is Apple only; build with DH_ENABLE_METAL=OFF"
#endif

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/ComputePipeline.h"

namespace MTL
{
    class ComputePipelineState;
}

namespace DH
{
    class MetalShaderModule;

    // MTLComputePipelineState. The threadgroup size comes from the shader's local_size and is
    // passed to dispatchThreadgroups by MetalCommandList::Dispatch.
    class DH_API MetalComputePipeline : public ComputePipeline
    {
      public:
        explicit MetalComputePipeline(const ComputePipelineDesc& desc);
        MetalComputePipeline(const MetalComputePipeline&) = delete;
        ~MetalComputePipeline() override;

        [[nodiscard]] MTL::ComputePipelineState* GetPipelineState() const { return mPipeline; }
        [[nodiscard]] const MetalShaderModule& GetComputeModule() const;

      private:
        MTL::ComputePipelineState* mPipeline = nullptr;
    };
}
