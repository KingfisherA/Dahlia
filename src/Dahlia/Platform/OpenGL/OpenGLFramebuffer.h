#pragma once

#include <map>
#include <vector>

#include "Dahlia/Dahlia-API.h"
#include "Dahlia/Graphics/Framebuffer.h"
#include "Dahlia/Platform/OpenGL/OpenGLContext.h"

namespace DH
{
    class OpenGLTexture2D;

    class DH_API OpenGLFramebuffer : public Framebuffer
    {
      public:
        explicit OpenGLFramebuffer(const FramebufferSpecification& spec);
        OpenGLFramebuffer(const OpenGLFramebuffer&) = delete;
        ~OpenGLFramebuffer() override;

        void Resize(size_t newWidth, size_t newHeight) override;

        [[nodiscard]] sRef<Texture2D> GetAttachmentTexture(size_t index = 0) const override;
        [[nodiscard]] const FramebufferSpecification& GetSpecification() const override
        {
            return mSpecification;
        }

        [[nodiscard]] GLuint GetID() const { return mFBO; }
        // Copies the multisampled colour attachments into their single sample textures. Called by
        // the command list when a render pass on this framebuffer ends.
        void Resolve() const;
        [[nodiscard]] bool HasDepth() const { return mHasDepth; }
        [[nodiscard]] bool HasStencil() const { return mHasStencil; }

      private:
        void CreateFramebuffer();
        void AttachSingleSample(size_t index, GLenum attachPoint);
        void DestroyAttachments();
        void DestroyFramebuffers();

        FramebufferSpecification mSpecification;
        GLuint mFBO = 0;
        // Multisampled framebuffers only: holds the single sample colour textures resolved into
        GLuint mResolveFBO = 0;
        bool mHasDepth = false, mHasStencil = false;

        // Indexed like the specification's attachments
        std::map<size_t, sRef<OpenGLTexture2D>> mTextureAttachments;
        std::vector<GLuint> mRenderbuffers;
        std::vector<GLenum> mResolveAttachPoints;
    };
}
