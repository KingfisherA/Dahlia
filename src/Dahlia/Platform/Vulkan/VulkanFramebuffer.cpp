#include <stdexcept>

#include "Dahlia/Platform/Vulkan/VulkanFramebuffer.h"
#include "Dahlia/Platform/Vulkan/VulkanTexture.h"

namespace DH
{
    VulkanFramebuffer::VulkanFramebuffer(const FramebufferSpecification& spec)
      : mSpecification(Prepare(spec))
    {
        CreateAttachments();
    }

    void VulkanFramebuffer::CreateAttachments()
    {
        mOwned.clear();
        mColourAttachments.clear();
        mDepth.reset();

        const Dimension2D size{ mSpecification.width, mSpecification.height };
        const auto samples = (uint32_t)mSpecification.samples;
        const bool multisampled = samples > 1;

        for (const FramebufferAttachment& spec : mSpecification.attachments)
        {
            Attachment attachment;
            attachment.format = spec.format;
            const bool depth = IsDepthFormat(spec.format);
            sRef<VulkanTexture2D> owned;

            // The texture rendered into, or resolved into when multisampled
            auto singleSample = [&](VulkanImage*& image, VkImageView& view, sRef<Texture>& texture)
            {
                if (spec.IsExisting())
                {
                    texture = spec.texture;
                    image = &AsVulkanImage(*spec.texture);
                    view = image->GetAttachmentView(spec.mipLevel, spec.layer);
                }
                else
                {
                    owned = make<VulkanTexture2D>(size, spec.format, true);
                    texture = owned;
                    image = owned.get();
                    view = owned->GetAttachmentView(0, 0);
                }
            };

            if (!multisampled)
            {
                singleSample(attachment.image, attachment.view, attachment.texture);
            }
            else
            {
                auto msaa = make<VulkanTexture2D>(size, spec.format, true, samples);
                attachment.texture = msaa;
                attachment.image = msaa.get();
                attachment.view = msaa->GetAttachmentView(0, 0);
                if (!depth && !spec.renderbuffer)
                    singleSample(attachment.resolveImage, attachment.resolveView, attachment.resolveTexture);
            }
            mOwned.push_back(owned);

            if (depth)
                mDepth = attachment;
            else
                mColourAttachments.push_back(attachment);
        }
    }

    void VulkanFramebuffer::Resize(size_t newWidth, size_t newHeight)
    {
        if (HasExistingAttachments())
            throw std::logic_error(
              "Framebuffers with existing attachments cannot be resized; create a new one");
        mSpecification.width = newWidth;
        mSpecification.height = newHeight;
        CreateAttachments(); // Old textures are destroyed once no frame in flight uses them
    }

    sRef<Texture2D> VulkanFramebuffer::GetAttachmentTexture(size_t index) const
    {
        if (index >= mOwned.size() || mSpecification.attachments[index].renderbuffer)
            return nullptr;
        if (mOwned[index])
            return mOwned[index];
        return GetExistingTexture2D(index);
    }
}
