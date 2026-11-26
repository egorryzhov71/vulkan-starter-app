#include "texture_image.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace lab3 {

TextureImage loadTextureImage(const std::filesystem::path& path) {
    // Read through std::filesystem so paths work with native filenames on Windows too.
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open texture: " + path.string());
    const std::vector<stbi_uc> encoded{std::istreambuf_iterator<char>(file), {}};
    if (file.bad() || encoded.empty() || encoded.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
        throw std::runtime_error("Cannot read texture: " + path.string());
    int width = 0, height = 0, channels = 0;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> decoded(
        stbi_load_from_memory(encoded.data(), static_cast<int>(encoded.size()),
                              &width, &height, &channels, STBI_rgb_alpha), stbi_image_free);
    if (!decoded) {
        const char* reason = stbi_failure_reason();
        throw std::runtime_error("Cannot decode texture " + path.string() + ": " +
                                 (reason ? reason : "unknown image error"));
    }
    if (width <= 0 || height <= 0 || static_cast<size_t>(width) >
        std::numeric_limits<size_t>::max() / 4 / static_cast<size_t>(height))
        throw std::runtime_error("Invalid texture dimensions: " + path.string());
    const size_t rowSize = static_cast<size_t>(width) * 4;
    TextureImage image{static_cast<uint32_t>(width), static_cast<uint32_t>(height),
                       std::vector<uint8_t>(rowSize * height)};
    for (int row = 0; row < height; ++row)
        std::copy_n(decoded.get() + static_cast<size_t>(height - 1 - row) * rowSize,
                    rowSize, image.pixels.data() + static_cast<size_t>(row) * rowSize);
    return image;
}

}
