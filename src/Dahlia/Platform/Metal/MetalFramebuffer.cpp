#include <stdexcept>

#include "Dahlia/Platform/Metal/MetalFramebuffer.h"
#include "Dahlia/Platform/Metal/MetalTexture.h"

namespace DH
{
    MetalFramebuffer::MetalFramebuffer(const FramebufferSpecification& spec)
      : mSpecification(Prepare(spec))
    {
        CreateAttachments();
    }

    void MetalFramebuffer::CreateAttachments()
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
            sRef<MetalTexture2D> owned;

            // The texture rendered into, or resolved into when multisampled
            auto singleSample = [&](sRef<Texture>& owner, MTL::Texture*& texture, uint32_t& level, uint32_t& depthPlane)
            {
                if (spec.IsExisting())
                {
                    owner = spec.texture;
                    texture = AsMetalTexture(*spec.texture).GetMetalTexture();
                    level = spec.mipLevel;
                    // Metal addresses 3D slices as depth planes (array slices would use setSlice)
                    depthPlane = spec.layer;
                }
                else
                {
                    owned = make<MetalTexture2D>(size, spec.format, true);
                    owner = owned;
                    texture = owned->GetMetalTexture();
                }
            };

            if (!multisampled)
            {
                singleSample(attachment.owner, attachment.texture, attachment.level, attachment.depthPlane);
            }
            else
            {
                auto msaa = make<MetalTexture2D>(size, spec.format, true, samples);
                attachment.owner = msaa;
                attachment.texture = msaa->GetMetalTexture();
                if (!depth && !spec.renderbuffer)
                    singleSample(attachment.resolveOwner,
                                 attachment.resolveTexture,
                                 attachment.resolveLevel,
                                 attachment.resolveDepthPlane);
            }
            mOwned.push_back(owned);

            if (depth)
                mDepth = attachment;
            else
                mColourAttachments.push_back(attachment);
        }
    }

    void MetalFramebuffer::Resize(size_t newWidth, size_t newHeight)
    {
        if (HasExistingAttachments())
            throw std::logic_error(
              "Framebuffers with existing attachments cannot be resized; create a new one");
        mSpecification.width = newWidth;
        mSpecification.height = newHeight;
        CreateAttachments();
    }

    sRef<Texture2D> MetalFramebuffer::GetAttachmentTexture(size_t index) const
    {
        if (index >= mOwned.size() || mSpecification.attachments[index].renderbuffer)
            return nullptr;
        if (mOwned[index])
            return mOwned[index];
        return GetExistingTexture2D(index);
    }
}
