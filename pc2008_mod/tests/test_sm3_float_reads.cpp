#include "Sm3FloatReads.h"
#include <array>
#include <cassert>
#include <vector>
using namespace hulkpc::sm3;
static constexpr uint32_t C(unsigned n){return 0xa0e40000u|n;}
static constexpr uint32_t R=0x80e40000u;
static constexpr uint32_t D=0x800f0000u;
int main(){
    const uint32_t code[]{0xffff0300u,0x0002fffeu,C(88),C(89),
        0x05000051u,C(7),C(8),C(9),C(10),C(11),
        0x0200001fu,0x80000005u,0x900f0000u,
        0x02000001u,D,C(2),0x03000002u,D,C(5),C(6),
        0x02000001u,D,R,0x0000ffffu};
    Sm3FloatReads reads;
    assert(ReadSm3FloatUses(std::span<const uint32_t>(code),2,reads));
    assert(reads.direct.count()==3&&reads.direct.test(2)&&reads.direct.test(5)&&reads.direct.test(6)&&!reads.relative);
    assert(reads.lanes[2]==15&&reads.lanes[5]==15&&reads.lanes[6]==15);
    const uint32_t narrow[]{0xffff0300u,0x02000001u,D,0xa0000003u,
        0x02000001u,D,0xa0550003u,0x02000001u,D,0xa0000004u,0xffffu};
    assert(ReadSm3FloatUses(std::span<const uint32_t>(narrow),2,reads));
    assert(reads.lanes[3]==3&&reads.lanes[4]==1);
    assert(ReadSm3FloatUses(std::span<const uint32_t>(code),2,reads));
    std::vector<std::array<unsigned,3>> out;
    auto emit=[&](unsigned r,unsigned n,unsigned s){out.push_back({r,n,s});};
    assert(ForEachSm3FloatSpan(reads,true,1,8,17,emit));
    assert((out==std::vector<std::array<unsigned,3>>{{2,1,18},{5,2,21}}));
    out.clear();assert(ForEachSm3FloatSpan(reads,false,1,8,17,emit));
    assert((out==std::vector<std::array<unsigned,3>>{{1,8,17}}));
    const uint32_t relative[]{0xfffe0300u,0x03000001u,D,C(8)|0x2000u,0xb0000000u,0xffffu};
    assert(ReadSm3FloatUses(std::span<const uint32_t>(relative),1,reads)&&reads.relative);
    out.clear();assert(ForEachSm3FloatSpan(reads,true,1,8,17,emit)&&out.size()==1&&out[0][1]==8);
    const uint32_t matrix[]{0xfffe0300u,0x03000014u,D,R,C(15),0xffffu};
    assert(ReadSm3FloatUses(std::span<const uint32_t>(matrix),1,reads)&&reads.relative);
    assert(!ForEachSm3FloatSpan(reads,true,250,7,0,emit));
    assert(!ForEachSm3FloatSpan(reads,true,0,7,250,emit));
    assert(!ReadSm3FloatUses(std::span<const uint32_t>(code).first(std::size(code)-1),2,reads));
    const uint32_t bad[]{0xffff0300u,0x02000001u,D,C(224),0xffffu};
    assert(!ReadSm3FloatUses(std::span<const uint32_t>(bad),2,reads));
    const uint32_t invalid[]{0xffff0300u,0x02000001u,D,0u,0xffffu};
    assert(!ReadSm3FloatUses(std::span<const uint32_t>(invalid),2,reads));
}
