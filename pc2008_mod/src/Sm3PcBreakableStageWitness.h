#pragma once
#include "Sm3SourceBreakableStages.h"

namespace hulkpc::sm3 {
// Original PC 2008 EIBruceBreakable, preferred image base 00400000.
// 425150/425180 and 426C21..426D1B prove the signed stage, handle and stride.
// Read must copy from a live, externally lifetime-protected PC address space.
// This is observation only, not authorization to replace a game Draw.
struct PcBreakableStageWitness {
    uint32_t object{},resource{},data{},stages{},count{},ordinal{},record{};
    uint32_t model{},havok{},instance{},mainSubmodel{},disabledSubmodel{};
    uint32_t field18{},field1c{};
    bool operator==(const PcBreakableStageWitness&)const=default;
};
inline constexpr uint32_t PcBruceBreakableVtable=0x007d15c4;
template<class Read>
bool ReadPcBreakableWord(Read& read,uint32_t base,uint32_t offset,uint32_t& output){
    if(!base||uint64_t(base)+offset+3>UINT32_MAX)return false;
    std::array<uint8_t,4> bytes{};
    if(!read(base+offset,std::span<uint8_t>(bytes)))return false;
    output=GeoU32(bytes.data());return true;
}
template<class Read>
bool ReadPcBreakableStageOnce(Read& read,uint32_t object,PcBreakableStageWitness& output){
    PcBreakableStageWitness w{};w.object=object;
    uint32_t vtable=0,relative=0,tagged=0,base=0;
    if(!ReadPcBreakableWord(read,object,0,vtable)||vtable!=PcBruceBreakableVtable||
       !ReadPcBreakableWord(read,object,0x114,w.resource)||!w.resource||
       !ReadPcBreakableWord(read,object,0x118,relative)||
       !ReadPcBreakableWord(read,w.resource,0x1fc,tagged)||!tagged)return false;
    // 5803E0: direct tagged base or indirect untagged base, then handle +4.
    if(tagged&1u)base=tagged&~1u;
    else if(!ReadPcBreakableWord(read,tagged,0,base))return false;
    if(!base||uint64_t(base)+relative>UINT32_MAX)return false;
    w.data=base+relative;
    if(uint64_t(object)+0xd6>UINT32_MAX)return false;
    std::array<uint8_t,1> ordinal{};
    if(!read(object+0xd6,std::span<uint8_t>(ordinal))||ordinal[0]>=128)return false;
    w.ordinal=ordinal[0];
    if(!ReadPcBreakableWord(read,w.data,0x38,w.stages)||w.stages<4||
       !ReadPcBreakableWord(read,w.stages-4,0,w.count)||!w.count||
       w.count>0x7fffffffu||w.ordinal>=w.count)return false;
    const uint64_t at=uint64_t(w.stages)+92u*w.ordinal;
    if(at+91>UINT32_MAX)return false;
    w.record=uint32_t(at);
    std::array<uint8_t,92> bytes{};
    if(!read(w.record,std::span<uint8_t>(bytes)))return false;
    w.field18=GeoU32(bytes.data()+0x18);w.field1c=GeoU32(bytes.data()+0x1c);
    w.model=GeoU32(bytes.data()+0x2c);w.havok=GeoU32(bytes.data()+0x30);
    w.instance=GeoU32(bytes.data()+0x34);w.mainSubmodel=GeoU32(bytes.data()+0x38);
    w.disabledSubmodel=GeoU32(bytes.data()+0x3c);
    output=w;return true;
}
template<class Read>
bool ObservePcBreakableStage(Read&& read,uint32_t object,PcBreakableStageWitness& output){
    PcBreakableStageWitness a{},b{};
    if(!ReadPcBreakableStageOnce(read,object,a)||!ReadPcBreakableStageOnce(read,object,b)||a!=b)return false;
    output=a;return true;
}
// The caller still needs independently authenticated QD identity, canonical
// bytes, active group/mesh selection and the exact material/pass owner.
inline bool MatchesPcSourceStageFields(const PcBreakableStageWitness& w,uint32_t ordinal,
                                       const SourceBreakableStage& s)noexcept{
    return w.ordinal==ordinal&&w.model==s.model&&w.havok==s.havok&&w.instance==s.instance&&
           w.mainSubmodel==s.mainSubmodel&&w.disabledSubmodel==s.disabledSubmodel;
}
}
