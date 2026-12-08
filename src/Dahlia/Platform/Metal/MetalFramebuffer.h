#pragma once

#if !defined(__APPLE__)
#error "The Metal backend is Apple only; build with DH_ENABLE_METAL=OFF"
#endif

#include <optional>
#include <vector>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/Framebuffer.h"

namespace MTL
{
    class Texture;
}

namespace DH
{
    class MetalTexture2D;

    // Attachments are MetalTexture2D render targets the framebuffer creates, or existing textures
    // (one mip level, or one depth plane of a 3D texture). Multisampled: every attachment is a
    // multisampled texture the framebuffer owns, and colour attachments (except renderbuffers) are
    // resolved into `resolveTexture` (owned, or the existing texture) when the pass ends.
    class DH_API MetalFramebuffer : public Framebuffer
    {
      public:
        struct Attachment
        {
            sRef<Texture> owner; // Keeps the texture alive
            MTL::Texture* texture = nullptr;
            uint32_t level = 0;
            uint32_t depthPlane = 0;
            Format format = Format::None;

            // Multisampled colour attachments only
            sRef<Texture> resolveOwner;
            MTL::Texture* resolveTexture = nullptr;
            uint32_t resolveLevel = 0;
            uint32_t resolveDepthPlane = 0;
        };

        explicit MetalFramebuffer(const FramebufferSpecification& spec);

        void Resize(size_t newWidth, size_t newHeight) override;

        [[nodiscard]] sRef<Texture2D> GetAttachmentTexture(size_t index = 0) const override;
        [[nodiscard]] const FramebufferSpecification& GetSpecification() const override
        {
            return mSpecification;
        }

        [[nodiscard]] const std::vector<Attachment>& GetColourAttachments() const
        {
            return mColourAttachments;
        }
        [[nodiscard]] const std::optional<Attachment>& GetDepthAttachment() const { return mDepth; }

      private:
        void CreateAttachments();

        FramebufferSpecification mSpecification;
        // Indexed like the specification: the texture GetAttachmentTexture returns (the resolve
        // texture when multisampled), null if existing or not available
        std::vector<sRef<MetalTexture2D>> mOwned;
        std::vector<Attachment> mColourAttachments;
        std::optional<Attachment> mDepth;
    };
}
