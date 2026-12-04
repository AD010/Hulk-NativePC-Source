#pragma once
#include <cstdint>

namespace hulkpc::gamma {
// Offline reference for Xenos PWL UNORM8 input. This is not sRGB.
// Based on the conversion described by Xenia's xenos.cc and Valve's
// X360GammaToLinear. No D3D9 sampler state or alpha is modified here.
// https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/xenos.cc
constexpr uint16_t DecodeByte(uint8_t code) noexcept {
    const unsigned slope = code < 64 ? 1 : code < 96 ? 2 : code < 192 ? 4 : 8;
    const unsigned bias = slope == 1 ? 0 : slope == 2 ? 64 : slope == 4 ? 256 : 1024;
    const unsigned n = unsigned(code) * slope - bias;
    return static_cast<uint16_t>(n + n * slope / 1024);
}
constexpr bool VerifyCurve() noexcept {
    for (unsigned i = 1; i < 256; ++i) {
        if (DecodeByte(static_cast<uint8_t>(i)) <= DecodeByte(static_cast<uint8_t>(i - 1))) return false;
    }
    return DecodeByte(0) == 0 && DecodeByte(63) == 63 &&
           DecodeByte(64) == 64 && DecodeByte(95) == 126 &&
           DecodeByte(96) == 128 && DecodeByte(191) == 509 &&
           DecodeByte(192) == 516 && DecodeByte(255) == 1023;
}
static_assert(VerifyCurve(), "invalid Xenos gamma reference");
} // namespace hulkpc::gamma
