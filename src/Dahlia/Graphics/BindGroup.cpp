#include <stdexcept>

#include "Dahlia/Graphics/BindGroup.h"
#include "Dahlia/Graphics/Buffer.h"
#include "Dahlia/Graphics/Texture.h"
#include "Dahlia/Platform/GPUContext.h"
#ifdef DH_VULKAN_ENABLED
#include "Dahlia/Platform/Vulkan/VulkanBindGroup.h"
#endif

namespace DH
{
    namespace
    {
        // OpenGL and Metal need no API objects for bind groups: the command list reads the
        // entries at draw time and binds each resource to the slot/argument index the pipeline
        // or shader module assigned to its (set, binding).
        class GenericBindGroupLayout final : public BindGroupLayout
        {
          public:
            explicit GenericBindGroupLayout(const std::vector<BindGroupLayoutEntry>& entries)
              : BindGroupLayout(entries)
            {
            }
        };

        class GenericBindGroup final : public BindGroup
        {
          public:
            GenericBindGroup(const sRef<BindGroupLayout>& layout,
                            const std::vector<BindGroupEntry>& entries)
              : BindGroup(layout, entries)
            {
            }
        };
    }

    BindGroup::BindGroup(const sRef<BindGroupLayout>& layout,
                         const std::vector<BindGroupEntry>& entries)
      : mLayout(layout)
      , mEntries(entries)
    {
        if (!mLayout)
            throw std::invalid_argument("A BindGroup needs a layout");

        for (const BindGroupEntry& entry : mEntries)
        {
            const BindGroupLayoutEntry* layoutEntry = nullptr;
            for (const BindGroupLayoutEntry& candidate : mLayout->GetEntries())
            {
                if (candidate.binding == entry.binding)
                    layoutEntry = &candidate;
            }

            if (layoutEntry == nullptr)
                throw std::invalid_argument("BindGroup entry binding " +
                                            std::to_string(entry.binding) +
                                            " is not in the layout");

            const bool isBuffer = IsBufferResource(layoutEntry->type);
            const bool isStorageImage = IsStorageImageResource(layoutEntry->type);
            const bool provided = isBuffer         ? entry.buffer != nullptr
                                  : isStorageImage ? entry.texture != nullptr
                                                   : entry.texture != nullptr && entry.sampler != nullptr;
            if (!provided)
                throw std::invalid_argument("BindGroup entry binding " +
                                            std::to_string(entry.binding) +
                                            " does not provide the resource its layout requires");

            if (layoutEntry->type == ShaderResourceType::StorageBuffer)
            {
                if (!(entry.buffer->GetDesc().usage & BufferUsage::Storage))
                    throw std::invalid_argument("BindGroup entry binding " +
                                                std::to_string(entry.binding) +
                                                " is a storage buffer but its Buffer was not "
                                                "created with BufferUsage::Storage");
                const uint32_t alignment = GPUContext::Get()->GetLimits().minStorageBufferOffsetAlignment;
                if (alignment > 1 && entry.offset % alignment != 0)
                    throw std::invalid_argument("BindGroup entry binding " +
                                                std::to_string(entry.binding) +
                                                " offset is not a multiple of "
                                                "GPULimits::minStorageBufferOffsetAlignment");
            }

            if (isStorageImage)
            {
                if (!(entry.texture->GetUsage() & TextureUsage::Storage))
                    throw std::invalid_argument("BindGroup entry binding " +
                                                std::to_string(entry.binding) +
                                                " is a storage image but its texture was not "
                                                "created with TextureUsage::Storage");
                if (entry.mipLevel >= entry.texture->GetMipLevelCount())
                    throw std::invalid_argument("BindGroup entry binding " +
                                                std::to_string(entry.binding) +
                                                " mipLevel is out of range");
            }

            if (!isBuffer)
            {
                const TextureType expected =
                  layoutEntry->type == ShaderResourceType::CombinedTextureSampler3D ||
                      layoutEntry->type == ShaderResourceType::StorageImage3D
                    ? TextureType::Texture3D
                    : TextureType::Texture2D;
                if (entry.texture->GetType() != expected)
                    throw std::invalid_argument(
                      "BindGroup entry binding " + std::to_string(entry.binding) + " needs a " +
                      (expected == TextureType::Texture3D ? "Texture3D" : "Texture2D"));
            }
        }
    }

    sRef<BindGroupLayout> BindGroupLayout::Create(const std::vector<BindGroupLayoutEntry>& entries)
    {
        for (const BindGroupLayoutEntry& entry : entries)
        {
            if (IsStorageImageResource(entry.type) && entry.stages != ShaderStage::Compute)
                throw std::invalid_argument("Storage image bind group layout entries must use "
                                            "ShaderStage::Compute only");
        }

        switch (GPUContext::GetAPI())
        {
            case GraphicsAPI::OpenGL:
                for (const BindGroupLayoutEntry& entry : entries)
                {
                    if (entry.type == ShaderResourceType::StorageBuffer ||
                        IsStorageImageResource(entry.type) || (entry.stages & ShaderStage::Compute))
                        ThrowComputeUnsupported();
                }
                return make<GenericBindGroupLayout>(entries);
            case GraphicsAPI::Metal:
                return make<GenericBindGroupLayout>(entries);
#ifdef DH_VULKAN_ENABLED
            case GraphicsAPI::Vulkan:
                return make<VulkanBindGroupLayout>(entries);
#endif
            default:
                throw std::runtime_error(
                  "BindGroupLayout is not implemented for this graphics API yet");
        }
    }

    sRef<BindGroup> BindGroup::Create(const sRef<BindGroupLayout>& layout,
                                      const std::vector<BindGroupEntry>& entries)
    {
        switch (GPUContext::GetAPI())
        {
            case GraphicsAPI::OpenGL:
            case GraphicsAPI::Metal:
                return make<GenericBindGroup>(layout, entries);
#ifdef DH_VULKAN_ENABLED
            case GraphicsAPI::Vulkan:
                return make<VulkanBindGroup>(layout, entries);
#endif
            default:
                throw std::runtime_error("BindGroup is not implemented for this graphics API yet");
        }
    }
}
