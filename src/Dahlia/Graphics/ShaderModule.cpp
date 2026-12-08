#include <algorithm>
#include <stdexcept>

#include <spirv_cross.hpp>

#include "Dahlia/Graphics/ShaderModule.h"
#include "Dahlia/Platform/GPUContext.h"
#include "Dahlia/Platform/OpenGL/OpenGLShaderModule.h"
#ifdef DH_VULKAN_ENABLED
#include "Dahlia/Platform/Vulkan/VulkanShaderModule.h"
#endif
#ifdef DH_METAL_ENABLED
#include "Dahlia/Platform/Metal/MetalShaderModule.h"
#endif

namespace DH
{
    sRef<ShaderModule> ShaderModule::Create(ShaderStage stage,
                                            std::span<const uint32_t> spirv,
                                            ShaderCompileFlags flags)
    {
        switch (GPUContext::GetAPI())
        {
            case GraphicsAPI::OpenGL:
                if (stage == ShaderStage::Compute)
                    ThrowComputeUnsupported();
                return make<OpenGLShaderModule>(stage, spirv);
#ifdef DH_VULKAN_ENABLED
            case GraphicsAPI::Vulkan:
                return make<VulkanShaderModule>(stage, spirv);
#endif
#ifdef DH_METAL_ENABLED
            case GraphicsAPI::Metal:
                return make<MetalShaderModule>(stage, spirv, flags);
#endif
            default:
                throw std::runtime_error("ShaderModule is not implemented for this graphics API yet");
        }
    }

    ShaderReflection ShaderModule::Reflect(ShaderStage stage, std::span<const uint32_t> spirv)
    {
        spirv_cross::Compiler compiler(spirv.data(), spirv.size());
        const spirv_cross::ShaderResources resources = compiler.get_shader_resources();

        ShaderReflection reflection;
        reflection.stage = stage;

        auto addResources = [&](const auto& list, ShaderResourceType type)
        {
            for (const spirv_cross::Resource& resource : list)
            {
                reflection.resources.push_back(
                  { resource.name,
                    compiler.get_decoration(resource.id, spv::DecorationDescriptorSet),
                    compiler.get_decoration(resource.id, spv::DecorationBinding),
                    type });
            }
        };
        addResources(resources.uniform_buffers, ShaderResourceType::UniformBuffer);
        addResources(resources.storage_buffers, ShaderResourceType::StorageBuffer);

        if (!resources.separate_images.empty() || !resources.separate_samplers.empty())
        {
            throw std::runtime_error("Shader uses separate textures/samplers, which Dahlia does not "
                                     "support (use combined samplers such as sampler2D)");
        }

        for (const spirv_cross::Resource& resource : resources.storage_images)
        {
            const spirv_cross::SPIRType& type = compiler.get_type(resource.type_id);
            if (type.image.arrayed || type.image.ms || type.image.dim == spv::DimBuffer ||
                (type.image.dim != spv::Dim2D && type.image.dim != spv::Dim3D))
            {
                throw std::runtime_error("Shader storage image '" + resource.name +
                                         "' is not an image2D or image3D, which are the only "
                                         "storage image types Dahlia supports");
            }
            if (type.image.format == spv::ImageFormatUnknown)
            {
                throw std::runtime_error("Shader storage image '" + resource.name +
                                         "' needs a format qualifier (r32f, rg32f, rgba8, rgba16f "
                                         "or rgba32f)");
            }
            reflection.resources.push_back(
              { resource.name,
                compiler.get_decoration(resource.id, spv::DecorationDescriptorSet),
                compiler.get_decoration(resource.id, spv::DecorationBinding),
                type.image.dim == spv::Dim3D ? ShaderResourceType::StorageImage3D
                                             : ShaderResourceType::StorageImage });
        }

        for (const spirv_cross::Resource& resource : resources.sampled_images)
        {
            const spirv_cross::SPIRType& type = compiler.get_type(resource.type_id);
            if (type.image.arrayed || type.image.ms ||
                (type.image.dim != spv::Dim2D && type.image.dim != spv::Dim3D))
            {
                throw std::runtime_error("Shader sampler '" + resource.name +
                                         "' is not a sampler2D or sampler3D, which are the only "
                                         "sampler types Dahlia supports");
            }
            reflection.resources.push_back(
              { resource.name,
                compiler.get_decoration(resource.id, spv::DecorationDescriptorSet),
                compiler.get_decoration(resource.id, spv::DecorationBinding),
                type.image.dim == spv::Dim3D ? ShaderResourceType::CombinedTextureSampler3D
                                             : ShaderResourceType::CombinedTextureSampler });
        }

        for (const spirv_cross::Resource& pc : resources.push_constant_buffers)
        {
            reflection.pushConstantSize =
              (uint32_t)compiler.get_declared_struct_size(compiler.get_type(pc.base_type_id));
        }

        if (stage == ShaderStage::Compute)
        {
            spirv_cross::SpecializationConstant x, y, z;
            compiler.get_work_group_size_specialization_constants(x, y, z);
            if (uint32_t(x.id) != 0 || uint32_t(y.id) != 0 || uint32_t(z.id) != 0)
                throw std::runtime_error("Compute shader workgroup sizes must be literal "
                                         "local_size_x/y/z values, not specialisation constants");

            reflection.workgroupSize = {
                std::max(compiler.get_execution_mode_argument(spv::ExecutionModeLocalSize, 0), 1u),
                std::max(compiler.get_execution_mode_argument(spv::ExecutionModeLocalSize, 1), 1u),
                std::max(compiler.get_execution_mode_argument(spv::ExecutionModeLocalSize, 2), 1u)
            };
        }

        return reflection;
    }
}
