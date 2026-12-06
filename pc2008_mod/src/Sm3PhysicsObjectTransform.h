#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulkpc::sm3 {
using PhysicsObjectMatrix=std::array<uint32_t,16>;
// PC 00601ba0 copies 64 bytes;
// 00602400 scales only offsets 00/04/08,10/14/18,20/24/28.
// 006212b0 and 0062e3f0 obtain the scale from resource +27c.
// This is an object command transform, NOT a BoneMats array.
// Finite input/output gate is additional bridge policy, not original code.
inline bool BuildPhysicsObjectTransform(const PhysicsObjectMatrix& source,uint32_t scaleBits,
                                       PhysicsObjectMatrix& output) noexcept {
    const float scale=std::bit_cast<float>(scaleBits);
    if(!std::isfinite(scale))return false;
    for(auto bits:source)if(!std::isfinite(std::bit_cast<float>(bits)))return false;
    auto next=source;
    if(scale!=1.0f){
        for(unsigned row=0;row<3;++row)for(unsigned col=0;col<3;++col){
            const unsigned lane=4*row+col;
            const float value=std::bit_cast<float>(source[lane])*scale;
            if(!std::isfinite(value))return false;
            next[lane]=std::bit_cast<uint32_t>(value);
        }
    }
    output=next;return true;
}
}
