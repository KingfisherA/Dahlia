#include <stdexcept>
#include <string>

#include "Dahlia/Platform/OpenGL/OpenGLFramebuffer.h"
#include "Dahlia/Platform/OpenGL/OpenGLTexture.h"
#include "Dahlia/Platform/OpenGL/OpenGLTypes.h"
#include "Dahlia/Utilities/Assert.h"

namespace DH
{
    static const char* FramebufferErrorToStr(GLenum errorCode)
    {
        switch (errorCode)
        {
            case GL_FRAMEBUFFER_UNDEFINED:
                return "Default framebuffer is not available.";
            case GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT:
                return "An attachment point to the framebuffer is incomplete";
            case GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT:
                return "The framebuffer has no attachments. Add at least one attachment.";
            case GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER:
                return "GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE is GL_NONE for a colour attachment "
                       "named by GL_DRAW_BUFFERi";
            case GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER:
                return "GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER";
            case GL_FRAMEBUFFER_UNSUPPORTED:
                return "Combination of attachment internal formats is not supported by the "
                       "OpenGL driver.";
            case GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE:
                return "Multisampled attachments do not all use the same number of samples.";
            case GL_FRAMEBUFFER_INCOMPLETE_LAYER_TARGETS:
                return "GL_FRAMEBUFFER_INCOMPLETE_LAYER_TARGETS";
            default:
                return "Unknown framebuffer error";
        }
    }

    OpenGLFramebuffer::OpenGLFramebuffer(const FramebufferSpecification& spec)
      : mSpecification(Prepare(spec))
    {
        CreateFramebuffer();
    }

    OpenGLFramebuffer::~OpenGLFramebuffer()
    {
        DestroyFramebuffers();
    }

    void OpenGLFramebuffer::DestroyFramebuffers()
    {
        DestroyAttachments();
        if (mFBO != 0)
            glDeleteFramebuffers(1, &mFBO);
        if (mResolveFBO != 0)
            glDeleteFramebuffers(1, &mResolveFBO);
        mFBO = 0;
        mResolveFBO = 0;
    }

    // Attaches a single sample attachment to the bound framebuffer: an existing texture, or a new
    // texture/renderbuffer the framebuffer owns
    void OpenGLFramebuffer::AttachSingleSample(size_t index, GLenum attachPoint)
    {
        const FramebufferAttachment& attachment = mSpecification.attachments[index];
        const auto width = (GLsizei)mSpecification.width;
        const auto height = (GLsizei)mSpecification.height;
        const GL::TextureFormat glFormat = GL::ToTextureFormat(attachment.format);

        if (attachment.IsExisting())
        {
            // The specification keeps the texture alive for as long as it is attached
            const OpenGLTextureBase& texture = AsOpenGLTexture(*attachment.texture);
            if (attachment.texture->GetType() == TextureType::Texture3D)
                glFramebufferTextureLayer(GL_FRAMEBUFFER,
                                          attachPoint,
                                          texture.GetID(),
                                          (GLint)attachment.mipLevel,
                                          (GLint)attachment.layer);
            else
                glFramebufferTexture2D(GL_FRAMEBUFFER,
                                       attachPoint,
                                       GL_TEXTURE_2D,
                                       texture.GetID(),
                                       (GLint)attachment.mipLevel);
            return;
        }

        if (attachment.renderbuffer)
        {
            GLuint rbo = 0;
            glGenRenderbuffers(1, &rbo);
            glBindRenderbuffer(GL_RENDERBUFFER, rbo);
            glRenderbufferStorage(GL_RENDERBUFFER, glFormat.internalFormat, width, height);
            glBindRenderbuffer(GL_RENDERBUFFER, 0);

            glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachPoint, GL_RENDERBUFFER, rbo);
            mRenderbuffers.push_back(rbo);
            return;
        }

        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     (GLint)glFormat.internalFormat,
                     width,
                     height,
                     0,
                     glFormat.pixelFormat,
                     glFormat.pixelType,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        glBindTexture(GL_TEXTURE_2D, 0);

        glFramebufferTexture2D(GL_FRAMEBUFFER, attachPoint, GL_TEXTURE_2D, tex, 0);
        mTextureAttachments.emplace(
          index,
          make<OpenGLTexture2D>(tex,
                                GL_TEXTURE_2D,
                                Dimension2D{ mSpecification.width, mSpecification.height },
                                attachment.format));
    }

    static void CheckComplete(const char* which)
    {
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error(std::string(which) +
                                     " creation failed: " + FramebufferErrorToStr(status));
    }

    void OpenGLFramebuffer::CreateFramebuffer()
    {
        DestroyFramebuffers();

        const auto width = (GLsizei)mSpecification.width;
        const auto height = (GLsizei)mSpecification.height;
        const auto samples = (GLsizei)mSpecification.samples;
        const bool multisampled = samples > 1;

        GLint previousFBO = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFBO);

        glGenFramebuffers(1, &mFBO);
        if (multisampled)
            glGenFramebuffers(1, &mResolveFBO);
        glBindFramebuffer(GL_FRAMEBUFFER, mFBO);

        mHasDepth = false;
        mHasStencil = false;
        GLenum colourIndex = 0;
        std::vector<GLenum> drawBuffers;
        std::vector<GLenum> resolveDrawBuffers;

        try
        {
            for (size_t i = 0; i < mSpecification.attachments.size(); i++)
            {
                const FramebufferAttachment& attachment = mSpecification.attachments[i];
                const bool isDepth = IsDepthFormat(attachment.format);

                GLenum attachPoint;
                if (isDepth)
                {
                    attachPoint = DH::HasStencil(attachment.format) ? GL_DEPTH_STENCIL_ATTACHMENT
                                                                    : GL_DEPTH_ATTACHMENT;
                    mHasDepth = true;
                    mHasStencil = DH::HasStencil(attachment.format);
                }
                else
                {
                    attachPoint = GL_COLOR_ATTACHMENT0 + colourIndex++;
                    drawBuffers.push_back(attachPoint);
                }

                if (!multisampled)
                {
                    AttachSingleSample(i, attachPoint);
                    continue;
                }

                // Multisampled storage is never sampled, so it is always a renderbuffer
                GLuint rbo = 0;
                glGenRenderbuffers(1, &rbo);
                glBindRenderbuffer(GL_RENDERBUFFER, rbo);
                glRenderbufferStorageMultisample(GL_RENDERBUFFER,
                                                 samples,
                                                 GL::ToTextureFormat(attachment.format).internalFormat,
                                                 width,
                                                 height);
                glBindRenderbuffer(GL_RENDERBUFFER, 0);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, attachPoint, GL_RENDERBUFFER, rbo);
                mRenderbuffers.push_back(rbo);

                // Colour is resolved into a single sample attachment of the resolve framebuffer,
                // at the same attachment point
                if (isDepth || attachment.renderbuffer)
                {
                    if (!isDepth)
                        resolveDrawBuffers.push_back(GL_NONE);
                    continue;
                }

                glBindFramebuffer(GL_FRAMEBUFFER, mResolveFBO);
                AttachSingleSample(i, attachPoint);
                glBindFramebuffer(GL_FRAMEBUFFER, mFBO);
                resolveDrawBuffers.push_back(attachPoint);
                mResolveAttachPoints.push_back(attachPoint);
            }

            if (drawBuffers.empty())
                glDrawBuffer(GL_NONE);
            else
                glDrawBuffers((GLsizei)drawBuffers.size(), drawBuffers.data());
            CheckComplete("Framebuffer");

            if (multisampled && !mResolveAttachPoints.empty())
            {
                glBindFramebuffer(GL_FRAMEBUFFER, mResolveFBO);
                glDrawBuffers((GLsizei)resolveDrawBuffers.size(), resolveDrawBuffers.data());
                CheckComplete("Resolve framebuffer");
            }
        }
        catch (const std::exception& e)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)previousFBO);
            DestroyFramebuffers();
            DH_FATAL(DH::OpenGLFramebuffer::CreateFramebuffer, e.what());
            throw;
        }

        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)previousFBO);
        CheckGLErrors("OpenGLFramebuffer::CreateFramebuffer");
    }

    void OpenGLFramebuffer::Resolve() const
    {
        if (mResolveAttachPoints.empty())
            return;

        // Blits are clipped by the scissor test
        const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);

        const auto width = (GLint)mSpecification.width;
        const auto height = (GLint)mSpecification.height;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, mFBO);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mResolveFBO);

        for (const GLenum attachPoint : mResolveAttachPoints)
        {
            // One attachment at a time: a blit writes every draw buffer from the one read buffer
            const size_t slot = attachPoint - GL_COLOR_ATTACHMENT0;
            std::vector<GLenum> drawBuffers(slot + 1, GL_NONE);
            drawBuffers[slot] = attachPoint;

            glReadBuffer(attachPoint);
            glDrawBuffers((GLsizei)drawBuffers.size(), drawBuffers.data());
            glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (scissor)
            glEnable(GL_SCISSOR_TEST);
        CheckGLErrors("OpenGLFramebuffer::Resolve");
    }

    void OpenGLFramebuffer::DestroyAttachments()
    {
        for (GLuint rbo : mRenderbuffers)
            glDeleteRenderbuffers(1, &rbo);

        // Textures are deleted when the last reference (e.g. a BindGroup) is released
        mTextureAttachments.clear();
        mRenderbuffers.clear();
        mResolveAttachPoints.clear();
    }

    void OpenGLFramebuffer::Resize(size_t newWidth, size_t newHeight)
    {
        if (HasExistingAttachments())
            throw std::logic_error(
              "Framebuffers with existing attachments cannot be resized; create a new one");
        mSpecification.width = newWidth;
        mSpecification.height = newHeight;

        CreateFramebuffer();
    }

    sRef<Texture2D> OpenGLFramebuffer::GetAttachmentTexture(size_t index) const
    {
        if (auto it = mTextureAttachments.find(index); it != mTextureAttachments.end())
            return it->second;

        return GetExistingTexture2D(index);
    }
}
