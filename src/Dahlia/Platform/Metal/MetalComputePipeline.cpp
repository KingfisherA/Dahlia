#include <stdexcept>
#include <string>

#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>

#include "Dahlia/Platform/Metal/MetalComputePipeline.h"
#include "Dahlia/Platform/Metal/MetalContext.h"
#include "Dahlia/Platform/Metal/MetalShaderModule.h"
#include "Dahlia/Utilities/Assert.h"

namespace DH
{
    MetalComputePipeline::MetalComputePipeline(const ComputePipelineDesc& desc)
      : ComputePipeline(desc)
    {
        MTL::Device* device = GPUContext::Get<MetalGPUContext>()->GetMetalDevice();

        NS::Error* error = nullptr;
        mPipeline = device->newComputePipelineState(GetComputeModule().GetFunction(), &error);
        if (mPipeline == nullptr)
        {
            const std::string message =
              error ? error->localizedDescription()->utf8String() : "unknown error";
            DH_FATAL(DH::MetalComputePipeline, "Failed to create compute pipeline: " << message);
            throw std::runtime_error("Metal compute pipeline creation failed: " + message);
        }

        // The pipeline's limit can be lower than the device's (e.g. heavy register use)
        const glm::uvec3 size = GetWorkgroupSize();
        if (size.x * size.y * size.z > mPipeline->maxTotalThreadsPerThreadgroup())
        {
            const auto limit = mPipeline->maxTotalThreadsPerThreadgroup();
            mPipeline->release();
            mPipeline = nullptr;
            throw std::runtime_error("Compute shader workgroup size (" +
                                     std::to_string(size.x * size.y * size.z) +
                                     " invocations) exceeds this Metal pipeline's limit of " +
                                     std::to_string(limit));
        }
    }

    MetalComputePipeline::~MetalComputePipeline()
    {
        if (mPipeline != nullptr)
            mPipeline->release();
    }

    const MetalShaderModule& MetalComputePipeline::GetComputeModule() const
    {
        return static_cast<const MetalShaderModule&>(*mDesc.computeShader);
    }
}
