#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace lab3 {

struct TextureImage {
    uint32_t width;
    uint32_t height;
    // RGBA8, bottom row first, matching the mesh's upward-increasing V axis.
    std::vector<uint8_t> pixels;
};

TextureImage loadTextureImage(const std::filesystem::path& path);

}
