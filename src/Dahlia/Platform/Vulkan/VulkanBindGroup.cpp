#include "Dahlia/Platform/Vulkan/VulkanBindGroup.h"
#include "Dahlia/Platform/Vulkan/VulkanBuffer.h"
#include "Dahlia/Platform/Vulkan/VulkanCommon.h"
#include "Dahlia/Platform/Vulkan/VulkanContext.h"
#include "Dahlia/Platform/Vulkan/VulkanTexture.h"

namespace DH
{
    static VkDescriptorType ToDescriptorType(ShaderResourceType type)
    {
        switch (type)
        {
            case ShaderResourceType::UniformBuffer:
                return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            case ShaderResourceType::StorageBuffer:
                return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            case ShaderResourceType::StorageImage:
            case ShaderResourceType::StorageImage3D:
                return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            default:
                return VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        }
    }

    static VkShaderStageFlags ToStageFlags(ShaderStage stages)
    {
        VkShaderStageFlags flags = 0;
        if (stages & ShaderStage::Vertex)
            flags |= VK_SHADER_STAGE_VERTEX_BIT;
        if (stages & ShaderStage::Fragment)
            flags |= VK_SHADER_STAGE_FRAGMENT_BIT;
        if (stages & ShaderStage::Compute)
            flags |= VK_SHADER_STAGE_COMPUTE_BIT;
        return flags;
    }

    VulkanBindGroupLayout::VulkanBindGroupLayout(const std::vector<BindGroupLayoutEntry>& entries)
      : BindGroupLayout(entries)
    {
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        for (const BindGroupLayoutEntry& entry : entries)
        {
            VkDescriptorSetLayoutBinding binding{};
            binding.binding = entry.binding;
            binding.descriptorType = ToDescriptorType(entry.type);
            binding.descriptorCount = 1;
            binding.stageFlags = ToStageFlags(entry.stages);
            bindings.push_back(binding);
        }

        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = (uint32_t)bindings.size();
        info.pBindings = bindings.data();
        DH_VK_CHECK(vkCreateDescriptorSetLayout(
                      GPUContext::Get<VulkanGPUContext>()->GetDevice(), &info, nullptr, &mLayout),
                    "vkCreateDescriptorSetLayout");
    }

    VulkanBindGroupLayout::~VulkanBindGroupLayout()
    {
        auto* ctx = GPUContext::Get<VulkanGPUContext>();
        ctx->DeferDestroy([device = ctx->GetDevice(), layout = mLayout]()
                          { vkDestroyDescriptorSetLayout(device, layout, nullptr); });
    }

    VulkanBindGroup::VulkanBindGroup(const sRef<BindGroupLayout>& layout,
                                     const std::vector<BindGroupEntry>& entries)
      : BindGroup(layout, entries)
    {
        auto* ctx = GPUContext::Get<VulkanGPUContext>();
        const VkDescriptorSetLayout setLayout =
          static_cast<const VulkanBindGroupLayout&>(*layout).GetLayout();

        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = ctx->GetDescriptorPool();
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &setLayout;
        DH_VK_CHECK(vkAllocateDescriptorSets(ctx->GetDevice(), &allocInfo, &mSet),
                    "vkAllocateDescriptorSets");

        std::vector<VkDescriptorBufferInfo> bufferInfos;
        std::vector<VkDescriptorImageInfo> imageInfos;
        bufferInfos.reserve(entries.size());
        imageInfos.reserve(entries.size());
        std::vector<VkWriteDescriptorSet> writes;

        for (const BindGroupEntry& entry : entries)
        {
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = mSet;
            write.dstBinding = entry.binding;
            write.descriptorCount = 1;

            ShaderResourceType type = ShaderResourceType::UniformBuffer;
            for (const BindGroupLayoutEntry& layoutEntry : layout->GetEntries())
            {
                if (layoutEntry.binding == entry.binding)
                    type = layoutEntry.type;
            }

            if (entry.buffer)
            {
                const auto& buffer = static_cast<const VulkanBuffer&>(*entry.buffer);
                bufferInfos.push_back({ buffer.GetBuffer(),
                                        entry.offset,
                                        entry.size != 0 ? entry.size : VK_WHOLE_SIZE });
                write.descriptorType = ToDescriptorType(type);
                write.pBufferInfo = &bufferInfos.back();
            }
            else if (IsStorageImageResource(type))
            {
                VulkanImage& texture = AsVulkanImage(*entry.texture);
                imageInfos.push_back(
                  { VK_NULL_HANDLE, texture.GetStorageView(entry.mipLevel), VK_IMAGE_LAYOUT_GENERAL });
                write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                write.pImageInfo = &imageInfos.back();
            }
            else
            {
                const VulkanImage& texture = AsVulkanImage(*entry.texture);
                const auto& sampler = static_cast<const VulkanSampler&>(*entry.sampler);
                imageInfos.push_back({ sampler.GetSampler(),
                                       texture.GetView(),
                                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL });
                write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                write.pImageInfo = &imageInfos.back();
            }
            writes.push_back(write);
        }

        vkUpdateDescriptorSets(ctx->GetDevice(), (uint32_t)writes.size(), writes.data(), 0, nullptr);
    }

    VulkanBindGroup::~VulkanBindGroup()
    {
        auto* ctx = GPUContext::Get<VulkanGPUContext>();
        // Keep the referenced resources alive until the set can no longer be in use
        ctx->DeferDestroy([device = ctx->GetDevice(),
                           pool = ctx->GetDescriptorPool(),
                           set = mSet,
                           entries = mEntries]() { vkFreeDescriptorSets(device, pool, 1, &set); });
    }

    VkPipelineLayout CreateVulkanPipelineLayout(const std::vector<sRef<BindGroupLayout>>& layouts,
                                                uint32_t pushConstantSize,
                                                VkShaderStageFlags pushConstantStages)
    {
        std::vector<VkDescriptorSetLayout> setLayouts;
        for (const sRef<BindGroupLayout>& layout : layouts)
        {
            if (!layout)
                throw std::invalid_argument("Vulkan pipelines cannot have empty bind group layouts");
            setLayouts.push_back(static_cast<const VulkanBindGroupLayout&>(*layout).GetLayout());
        }

        VkPushConstantRange pushRange{ pushConstantStages, 0, pushConstantSize };
        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = (uint32_t)setLayouts.size();
        layoutInfo.pSetLayouts = setLayouts.data();
        layoutInfo.pushConstantRangeCount = pushConstantSize > 0 ? 1 : 0;
        layoutInfo.pPushConstantRanges = &pushRange;

        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        DH_VK_CHECK(vkCreatePipelineLayout(GPUContext::Get<VulkanGPUContext>()->GetDevice(),
                                           &layoutInfo,
                                           nullptr,
                                           &pipelineLayout),
                    "vkCreatePipelineLayout");
        return pipelineLayout;
    }
}
