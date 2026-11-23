#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace eh {

/// Tightly packed RGBA8 image, first row is the top row.
struct ImageRgba {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels;
};

/// Write an RGBA8 image as a PNG. Creates parent directories? No: the caller
/// must ensure the destination directory exists.
bool writePng(const std::string& path, const ImageRgba& image, std::string& error);

}  // namespace eh
