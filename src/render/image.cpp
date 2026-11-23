#include "render/image.hpp"

#include <cstdio>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace eh {

bool writePng(const std::string& path, const ImageRgba& image, std::string& error) {
    if (image.width == 0 || image.height == 0 ||
        image.pixels.size() != static_cast<size_t>(image.width) * image.height * 4) {
        error = "invalid image dimensions or buffer size";
        return false;
    }
    const int stride = static_cast<int>(image.width * 4);
    const int ok = stbi_write_png(path.c_str(), static_cast<int>(image.width),
                                  static_cast<int>(image.height), 4, image.pixels.data(),
                                  stride);
    if (!ok) {
        error = "failed to write PNG to '" + path + "'";
        return false;
    }
    return true;
}

}  // namespace eh
