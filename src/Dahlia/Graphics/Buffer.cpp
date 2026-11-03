#include <stdexcept>

#include "Dahlia/Graphics/Buffer.h"
#include "Dahlia/Platform/GPUContext.h"
#include "Dahlia/Platform/OpenGL/OpenGLBuffer.h"

namespace DH
{
    sRef<Buffer> Buffer::Create(const BufferDesc& desc, const void* initialData)
    {
        switch (GPUContext::GetAPI())
        {
            case GraphicsAPI::OpenGL:
                return make<OpenGLBuffer>(desc, initialData);
            default:
                throw std::runtime_error("Buffer is not implemented for this graphics API yet");
        }
    }
}
