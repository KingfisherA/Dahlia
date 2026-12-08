#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include <glm/vec3.hpp>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/GraphicsTypes.h"
#include "Dahlia/Utilities/Memory.h"

namespace DH
{
    // Shaders are authored once as Vulkan flavoured GLSL (#version 450, explicit set/binding and
    // push_constant blocks) and compiled offline to SPIR-V with glslc. Each backend translates the
    // SPIR-V at load time:
    //   OpenGL -> GLSL 410 via SPIRV-Cross     Vulkan -> used directly     Metal -> MSL via SPIRV-Cross
    //
    // Authoring rules imposed by OpenGL 4.1:
    //   * Uniform and push_constant blocks must be std140 compatible (no scalar/vec2 arrays).
    //   * Use combined image samplers (sampler2D/sampler3D), not separate texture/sampler objects.
    //
    // Compute shaders, storage buffers (`buffer` blocks, std430) and storage images
    // (image2D/image3D) are Vulkan and Metal only; using them on OpenGL throws. Vertex and fragment
    // shaders may read storage buffers but should declare them `readonly`. Storage images are
    // compute only, must declare a format qualifier (see IsStorageImageFormat) and should be
    // `writeonly` or `readonly` where possible (read_write images need extra Metal support).
    // Compute shaders must give their workgroup size with literal local_size_x/y/z values (not
    // specialisation constants).
    enum class ShaderResourceType : uint8_t
    {
        UniformBuffer = 0,
        CombinedTextureSampler,   // sampler2D, bound to a Texture2D
        CombinedTextureSampler3D, // sampler3D, bound to a Texture3D
        StorageBuffer,            // `buffer` block, bound to a Buffer with BufferUsage::Storage
        StorageImage,             // image2D, bound to a Texture2D with TextureUsage::Storage
        StorageImage3D            // image3D, bound to a Texture3D with TextureUsage::Storage
    };

    [[nodiscard]] constexpr bool IsStorageImageResource(ShaderResourceType type) noexcept
    {
        return type == ShaderResourceType::StorageImage || type == ShaderResourceType::StorageImage3D;
    }

    [[nodiscard]] constexpr bool IsBufferResource(ShaderResourceType type) noexcept
    {
        return type == ShaderResourceType::UniformBuffer || type == ShaderResourceType::StorageBuffer;
    }

    [[nodiscard]] constexpr bool IsTextureResource(ShaderResourceType type) noexcept
    {
        return type == ShaderResourceType::CombinedTextureSampler ||
               type == ShaderResourceType::CombinedTextureSampler3D;
    }

    // Options applied when a backend compiles a shader module
    enum class ShaderCompileFlags : uint8_t
    {
        None = 0,
        // IEEE conformant floating point: no reassociation or other value changing optimisations
        // (needed by error-free transformations such as double-float arithmetic).
        //   Metal:  MTLMathModeSafe instead of the default fast math
        //   Vulkan: no effect; mark the expressions `precise` in GLSL (SPIR-V NoContraction)
        PreciseMath = 1 << 0
    };

    constexpr ShaderCompileFlags operator|(ShaderCompileFlags a, ShaderCompileFlags b) noexcept
    {
        return static_cast<ShaderCompileFlags>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
    }

    constexpr bool operator&(ShaderCompileFlags a, ShaderCompileFlags b) noexcept
    {
        return (static_cast<uint8_t>(a) & static_cast<uint8_t>(b)) != 0;
    }

    struct DH_API ShaderResource
    {
        std::string name;
        uint32_t set = 0;
        uint32_t binding = 0;
        ShaderResourceType type = ShaderResourceType::UniformBuffer;
    };

    struct DH_API ShaderReflection
    {
        ShaderStage stage = ShaderStage::None;
        std::vector<ShaderResource> resources;
        uint32_t pushConstantSize = 0; // In bytes, 0 if the stage has no push_constant block
        glm::uvec3 workgroupSize{ 0 }; // Compute only: local_size_x/y/z
    };

    class DH_API ShaderModule
    {
      public:
        virtual ~ShaderModule() = default;

        [[nodiscard]] ShaderStage GetStage() const { return mReflection.stage; }
        [[nodiscard]] const ShaderReflection& GetReflection() const { return mReflection; }

        static sRef<ShaderModule> Create(ShaderStage stage,
                                         std::span<const uint32_t> spirv,
                                         ShaderCompileFlags flags = ShaderCompileFlags::None);

        // Extract resource bindings and push constant size from SPIR-V
        static ShaderReflection Reflect(ShaderStage stage, std::span<const uint32_t> spirv);

      protected:
        ShaderReflection mReflection;
    };
}
