#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulk::xex::tu1 {
inline uint32_t OriginBits(double value) noexcept {
    const float single = static_cast<float>(value);
    return single > -1.0f ? 0xc0a00000u : std::bit_cast<uint32_t>(single);
}
inline double Scale(double f12) noexcept {
    return static_cast<double>(static_cast<float>(f12 * 2.0));
}
inline double Target(double f0, double f13, double f10) noexcept {
    return static_cast<double>(static_cast<float>(std::fma(f0, f13, f10)));
}
inline bool RejectLedge(double x, double y, double z) noexcept {
    return y < -30.0 && x > -3400.0 && x < -2600.0 && z > 1950.0 && z < 2450.0;
}
}
