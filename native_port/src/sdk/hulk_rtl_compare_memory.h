#pragma once
#include <cstdint>
namespace hulk::rtl {
// XDK RtlCompareMemory returns the number of equal bytes at corresponding
// positions throughout the requested range, not memcmp's ordering result or a common-prefix length.
inline std::uint32_t CountEqualBytes(const std::uint8_t* first,
                                     const std::uint8_t* second,
                                     std::uint32_t length) noexcept {
    std::uint32_t equal = 0;
    for (std::uint32_t i = 0; i < length; ++i) {
        if (first[i] == second[i]) ++equal;
    }
    return equal;
}
}  // namespace hulk::rtl
