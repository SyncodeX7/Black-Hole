#pragma once

#include <cstddef>
#include <cstdint>

namespace eh::shaders {

struct Spirv {
    const uint8_t* data = nullptr;
    std::size_t size = 0;
};

Spirv blackholeCompute();
Spirv tonemapVertex();
Spirv tonemapFragment();

}  // namespace eh::shaders
