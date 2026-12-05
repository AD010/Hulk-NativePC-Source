#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace hulkpc::sm3 {
// HULK.EXE 005a369c deserializes the first 16 bytes in order, then
// reads two bytes at +18/+19, u16 at +1a, and four u16 at +10..+16.
// The archive and in-memory group descriptor are both 28 bytes, but
// the last 12 bytes have different field order. The two following
// name/encoded-word arrays retain their original order.
using PcDescriptorBytes=std::array<uint8_t,28>;
inline constexpr PcDescriptorBytes PcDescriptorToWire(std::span<const uint8_t,28> runtime) noexcept {
    PcDescriptorBytes wire{};
    for(unsigned i=0;i<16;++i)wire[i]=runtime[i];
    for(unsigned i=0;i<4;++i)wire[16+i]=runtime[24+i];
    for(unsigned i=0;i<8;++i)wire[20+i]=runtime[16+i];
    return wire;
}
inline constexpr PcDescriptorBytes PcDescriptorToRuntime(std::span<const uint8_t,28> wire) noexcept {
    PcDescriptorBytes runtime{};
    for(unsigned i=0;i<16;++i)runtime[i]=wire[i];
    for(unsigned i=0;i<8;++i)runtime[16+i]=wire[20+i];
    for(unsigned i=0;i<4;++i)runtime[24+i]=wire[16+i];
    return runtime;
}
}
