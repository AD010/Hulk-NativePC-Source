#include "sdk/hulk_rtl_compare_memory.h"
#include <array>
#include <cassert>
#include <cstdint>
int main() {
    constexpr std::array<std::uint8_t, 16> first{
        0x00,0x01,0x7F,0x80,0xFF,0x10,0x20,0x30,
        0x40,0x50,0x60,0x70,0xAA,0xBB,0xCC,0xDD};
    auto equal=first;
    assert(hulk::rtl::CountEqualBytes(first.data(),equal.data(),16u)==16u);
    equal[0]=0xFE; equal[7]=0x31; equal[15]=0xDC;
    assert(hulk::rtl::CountEqualBytes(first.data(),equal.data(),16u)==13u);
    assert(hulk::rtl::CountEqualBytes(first.data(),equal.data(),1u)==0u);
    assert(hulk::rtl::CountEqualBytes(first.data(),equal.data(),7u)==6u);
    assert(hulk::rtl::CountEqualBytes(first.data(),equal.data(),8u)==6u);
    assert(hulk::rtl::CountEqualBytes(first.data(),equal.data(),16u)==13u);
    assert(hulk::rtl::CountEqualBytes(nullptr,nullptr,0u)==0u);
    auto suffix=first; suffix[0]=0; suffix[1]=0xFE; suffix[2]=0x7F;
    suffix[3]=0x80; suffix[4]=0;
    assert(hulk::rtl::CountEqualBytes(first.data(),suffix.data(),16u)==14u);
    return 0;
}
