#include <stdexcept>
#include <string>

#include "Dahlia/Graphics/PipelineValidation.h"
#include "Dahlia/Graphics/ShaderModule.h"

#include "Dahlia/Graphics/GraphicsPipeline.h"
#include "Dahlia/Platform/GPUContext.h"
#include "Dahlia/Platform/OpenGL/OpenGLGraphicsPipeline.h"
#ifdef DH_VULKAN_ENABLED
#include "Dahlia/Platform/Vulkan/VulkanGraphicsPipeline.h"
#endif
#ifdef DH_METAL_ENABLED
#include "Dahlia/Platform/Metal/MetalGraphicsPipeline.h"
#endif

namespace DH
{
    GraphicsPipeline::GraphicsPipeline(const GraphicsPipelineDesc& desc)
      : mDesc(desc)
    {
        if (!mDesc.vertexShader || !mDesc.fragmentShader)
            throw std::invalid_argument("A graphics pipeline needs a vertex and fragment shader");
        Validate();
    }

    void GraphicsPipeline::Validate() const
    {
        if (mDesc.vertexShader->GetStage() != ShaderStage::Vertex)
            throw std::invalid_argument("GraphicsPipelineDesc::vertexShader is not a vertex shader");
        if (mDesc.fragmentShader->GetStage() != ShaderStage::Fragment)
            throw std::invalid_argument(
              "GraphicsPipelineDesc::fragmentShader is not a fragment shader");
        if (mDesc.blend.size() > 1 &&
            mDesc.blend.size() != mDesc.targetLayout.colourFormats.size())
            throw std::invalid_argument(
              "GraphicsPipelineDesc::blend must have 0, 1 or one entry per colour attachment in "
              "targetLayout");

        for (const sRef<ShaderModule>& module : { mDesc.vertexShader, mDesc.fragmentShader })
        {
            for (const ShaderResource& resource : module->GetReflection().resources)
            {
                if (IsStorageImageResource(resource.type))
                    throw std::invalid_argument("Storage image '" + resource.name +
                                                "' used in a vertex/fragment shader; storage images "
                                                "are compute only");
            }
            ValidatePipelineLayout(*module, mDesc.bindGroupLayouts, mDesc.pushConstantSize, "GraphicsPipeline");
        }
    }

    sRef<GraphicsPipeline> GraphicsPipeline::Create(const GraphicsPipelineDesc& desc)
    {
        switch (GPUContext::GetAPI())
        {
            case GraphicsAPI::OpenGL:
                return make<OpenGLGraphicsPipeline>(desc);
#ifdef DH_VULKAN_ENABLED
            case GraphicsAPI::Vulkan:
                return make<VulkanGraphicsPipeline>(desc);
#endif
#ifdef DH_METAL_ENABLED
            case GraphicsAPI::Metal:
                return make<MetalGraphicsPipeline>(desc);
#endif
            default:
                throw std::runtime_error(
                  "GraphicsPipeline is not implemented for this graphics API yet");
        }
    }
}
