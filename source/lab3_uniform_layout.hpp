#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace lab3 {


inline uint32_t uniformStride(uint32_t recordSize, uint64_t minimumAlignment) {
    const uint64_t alignment = minimumAlignment == 0 ? 1 : minimumAlignment;
    if (recordSize == 0 || alignment > std::numeric_limits<uint32_t>::max())
        throw std::runtime_error("Unsupported dynamic uniform buffer alignment");
    const uint64_t stride = ((uint64_t(recordSize) + alignment - 1) / alignment) * alignment;
    if (stride > std::numeric_limits<uint32_t>::max())
        throw std::runtime_error("Dynamic uniform stride exceeds the offset limit");
    return static_cast<uint32_t>(stride);
}

}
