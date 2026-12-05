#include "Sm3FloatLaneProof.h"
#include <cassert>
using namespace hulkpc::sm3;
int main(){
    // Exhaust every possible source swizzle; do not depend on dest masks.
    for(unsigned sw=0;sw<256;++sw){
        unsigned expected=0;
        for(unsigned i=0;i<4;++i)expected|=1u<<((sw>>(2*i))&3);
        assert(ConstantSourceMask(0xa0000000u|(sw<<16),1)==expected);
        assert(ConstantSourceMask(0xa1000000u|(sw<<16),1)==15);
        assert(ConstantSourceMask(0xa0000000u|(sw<<16),20)==15);
    }
    std::array<uint8_t,256> reads{},widths{};std::bitset<256> full,proven;
    reads[5]=1;reads[6]=3;reads[7]=8;reads[8]=7;
    widths[10]=1;widths[11]=2;widths[12]=3;
    assert(ProvePartialFloatRange(reads,true,false,5,2,10,full,widths,proven));
    assert(proven.count()==2&&proven[10]&&proven[11]);
    auto old=proven;
    assert(!ProvePartialFloatRange(reads,true,false,7,1,10,full,widths,proven)&&proven==old);
    assert(!ProvePartialFloatRange(reads,false,false,5,1,10,full,widths,proven)&&proven==old);
    assert(!ProvePartialFloatRange(reads,true,true,5,1,10,full,widths,proven)&&proven==old);
    assert(!ProvePartialFloatRange(reads,true,false,255,2,10,full,widths,proven)&&proven==old);
    assert(!ProvePartialFloatRange(reads,true,false,5,2,255,full,widths,proven)&&proven==old);
    assert(!ProvePartialFloatRange(reads,true,false,9,1,10,full,widths,proven)&&proven==old);
    assert(!ProvePartialFloatRange(reads,true,false,5,1,13,full,widths,proven)&&proven==old);
    assert(ProvePartialFloatRange(reads,true,false,8,1,12,full,widths,proven)&&proven[12]);
    full.set(13);assert(ProvePartialFloatRange(reads,false,true,7,1,13,full,widths,proven));
}
