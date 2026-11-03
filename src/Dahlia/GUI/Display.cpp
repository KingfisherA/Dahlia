#include <stdexcept>

#include "Dahlia/GUI/Display.h"
#include "Dahlia/Platform/OpenGL/OpenGLDisplay.h"

namespace DH
{
    Display* Display::Create(GPUContext* ctx, const DisplayProps& properties)
    {
        switch (ctx->GetContextAPI())
        {
            case GraphicsAPI::OpenGL:
                return new OpenGLDisplay(ctx, properties);
            default:
                throw std::runtime_error("No display implementation for this graphics API");
        }
    }
}
