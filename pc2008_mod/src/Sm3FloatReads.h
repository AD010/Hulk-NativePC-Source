#pragma once
// SM3 token stream: derive physical float constant reads. CTAB allocation
// can contain holes. Do not require or upload unused logical values.
// Relative addressing is deliberately conservative: retain the entire
// declared bank if any relative float constant operand is present.
#include <bitset>
#include <span>
#include <cstdint>
#include <cstddef>
#include "Sm3FloatLaneProof.h"
namespace hulkpc::sm3 {
struct Sm3FloatReads {
    std::bitset<256> direct;
    bool relative{};
    std::array<uint8_t,256> lanes{};
};
template<class Word>
bool ReadSm3FloatUses(std::span<const Word> code,unsigned stage,Sm3FloatReads& out) noexcept {
    if((stage!=1&&stage!=2)||code.size()<3||code.front()!=(stage==1?0xfffe0300u:0xffff0300u))return false;
    Sm3FloatReads v;
    const unsigned limit=stage==1?256:224;
    size_t at=1;
    while(at<code.size()){
        const uint32_t t=code[at],op=t&65535u;
        if(op==65535u){
            if(t!=65535u||at+1!=code.size())return false;
            out=v;return true;
        }
        const unsigned n=op==65534u?(t>>16)&32767u:(t>>24)&15u;
        if((t&0x80000000u)||(op==65534u&&!n)||n>=code.size()-at)return false;
        // COMMENT contains arbitrary words; DCL has a semantic token.
        // DEFB, DEFI and DEF have literal immediate operands, not reads.
        if(op==31u||op==47u||op==48u||op==81u){
            const unsigned expected=op==31u||op==47u?2u:5u;
            if(n!=expected)return false;
        }else if(op!=65534u){
            for(unsigned i=1;i<=n;++i){
                const uint32_t p=code[at+i];
                if(!(p&0x80000000u))return false;
                const unsigned type=((p>>28)&7u)|((p>>8)&24u);
                if(type==2u){
                    const unsigned reg=p&2047u;
                    if(reg>=limit)return false;
                    v.direct.set(reg);
                    v.lanes[reg]|=ConstantSourceMask(p,op);
                    // Matrix instructions implicitly read consecutive constants.
                    if((p&0x2000u)||(op>=20u&&op<=24u))v.relative=true;
                }else if(type>=11u&&type<=13u){
                    // SM3 physical float constants do not use these
                    // extended register banks in D3D9 VS/PS profiles.
                    return false;
                }
            }
        }
        at+=1+n;
    }
    return false;
}
// Split a CTAB physical span into contiguous actually read intervals.
// If analysis failed or relative/implicit addressing was detected, retain
// the entire span. Logical source offset follows the physical displacement.
template<class Emit>
bool ForEachSm3FloatSpan(const Sm3FloatReads& uses,bool known,unsigned reg,unsigned count,
                         unsigned source,Emit&& emit){
    if(!count||reg>=256||count>256-reg||source>=256||count>256-source)return false;
    if(!known||uses.relative){emit(reg,count,source);return true;}
    const unsigned end=reg+count;
    for(unsigned i=reg;i<end;){
        if(!uses.direct.test(i)){++i;continue;}
        unsigned j=i+1;
        while(j<end&&uses.direct.test(j))++j;
        emit(i,j-i,source+i-reg);i=j;
    }
    return true;
}
}
