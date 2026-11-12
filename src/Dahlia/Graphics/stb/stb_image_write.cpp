// stb's HDR writer uses sprintf, which macOS's SDK marks deprecated
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include "Dahlia/Graphics/Texture.h"

namespace DH
{
    bool WritePNG(const std::string& path, const uint32_t width, const uint32_t height, const uint32_t channels, const uint8_t* data)
    {
        if (width == 0 || height == 0 || channels < 1 || channels > 4 || data == nullptr)
            return false;
        return stbi_write_png(path.c_str(), (int)width, (int)height, (int)channels, data, (int)(width * channels)) != 0;
    }
}
