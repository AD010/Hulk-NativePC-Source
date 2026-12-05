#pragma once
#include <array>
#include <bitset>
#include <cstdint>
#include <cstddef>
#include <span>

namespace hulkpc::sm3 {
// A conservative upper bound on selected source components. Unknown opcodes,
// source modifiers, and relative/matrix addressing never permit partial data.
inline bool OrdinaryFloatSwizzle(unsigned op) noexcept {
    switch(op){
    case 1:case 2:case 3:case 4:case 5:case 6:case 7:case 8:case 9:
    case 10:case 11:case 12:case 13:case 14:case 15:case 16:case 17:
    case 18:case 19:case 32:case 35:case 36:case 88:case 90:
        return true;
    default:return false;
    }
}
inline uint8_t ConstantSourceMask(uint32_t operand,unsigned op) noexcept {
    // Swizzle occupies bits 16..23. Modified operands are deliberately
    // excluded from narrowing (DZ/DW, for example, may divide by a lane).
    if(!OrdinaryFloatSwizzle(op)||(operand&0x0f000000u))return 15;
    unsigned mask=0;
    for(unsigned i=0;i<4;++i)mask|=1u<<((operand>>(16+2*i))&3u);
    return static_cast<uint8_t>(mask);
}
struct PartialFloatBanks {
    std::array<uint8_t,256> vs{},ps{}; // authored prefix widths 1..3; 0=absent
};
// Always check against the *original* full-valid mask, not an accumulated
// proof from another physical mapping of the same logical source register.
inline bool ProvePartialFloatRange(const std::array<uint8_t,256>& reads,bool known,bool relative,
        unsigned reg,unsigned count,unsigned source,const std::bitset<256>& full,
        const std::array<uint8_t,256>& widths,std::bitset<256>& proven) noexcept {
    if(!count||reg>=256||count>256-reg||source>=256||count>256-source)return false;
    auto result=proven;
    for(unsigned i=0;i<count;++i){
        if(full.test(source+i))continue;
        const unsigned width=widths[source+i],mask=reads[reg+i];
        if(!known||relative||!width||width>3||!mask||(mask&~((1u<<width)-1)))return false;
        result.set(source+i);
    }
    proven=result;return true;
}
}
