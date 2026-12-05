#include "Sm3AuthoredPass.h"
#include <cassert>
using namespace hulkpc::sm3;
int main(){
    AuthoredMaterialRecord m{};
    m.slots=5;
    m.fields={{0,0,4,10,0x3280000,{1,2,3,4}},
              {1,0,3,11,0x2260001,{5,6,7,0}},
              {3,1,1,13,0x2a0003,{0x12345678,0,0,0}},
              {4,2,1,14,0x2c0004,{1,0,0,0}}};
    MaterialPass p{{83,5,34},0,5};
    const std::array<MaterialRun,5> runs{{
        {1,2,1,0,20,1,10},{2,2,1,1,21,1,11},{2,2,1,2,22,1,12},
        {2,3,1,3,4,1,13},{2,3,0,69,5,1,15}}};
    AuthoredPassNeeds needs;
    assert(GetAuthoredPassNeeds(m,p,runs,needs));
    assert(needs.floats.count()==3&&needs.textures.count()==1);
    assert(needs.external[1]==32&&needs.occupied[1]==48);
    AuthoredFloatBlock f;
    assert(PrepareAuthoredFloats(m,needs,{},f));
    assert(f.valid[0]==1&&f.valid[1]==0&&f.valid[2]==0&&f.slots[0]==m.fields[0].words);
    assert(f.partialWidth[0]==0&&f.partialWidth[1]==3&&f.partialWidth[2]==0&&f.slots[1]==m.fields[1].words);
    std::array<RawMaterialSlot,5> live{};
    std::array<uint8_t,5> valid{};
    live[1]={5,6,7,0xabcdef01};live[2]={10,20,30,40};valid[1]=valid[2]=1;
    assert(PrepareAuthoredFloats(m,needs,{live,valid},f));
    assert(f.valid[0]==1&&f.valid[1]==1&&f.valid[2]==1&&f.valid[3]==0&&f.valid[4]==0);
    assert(f.slots[1][3]==0xabcdef01&&f.partialWidth[1]==0);
    live[1][1]=99;assert(!PrepareAuthoredFloats(m,needs,{live,valid},f));assert(f.slots[1][1]==6);
    live[1][1]=6;valid[2]=2;assert(!PrepareAuthoredFloats(m,needs,{live,valid},f));valid[2]=1;
    assert(!PrepareAuthoredFloats(m,needs,{std::span<const RawMaterialSlot>(live).first(4),valid},f));
    auto bad=runs;bad[1].nameCrc=99;assert(!GetAuthoredPassNeeds(m,p,bad,needs));
    bad=runs;bad[2].slot=4;assert(!GetAuthoredPassNeeds(m,p,bad,needs));
    bad=runs;bad[3].slot=2;assert(!GetAuthoredPassNeeds(m,p,bad,needs));
    bad=runs;bad[4].reg=4;assert(!GetAuthoredPassNeeds(m,p,bad,needs));
    bad=runs;bad[2].registerSet=0;assert(!GetAuthoredPassNeeds(m,p,bad,needs));
    WorldExternalSigns external{};external.known[1]=32;
    WorldResolvedSigns resolved{};
    WorldSourceSign mode=WorldSourceSign::Linear;
    auto sign=[&](uint32_t id,WorldSourceSign& out){out=mode;return id==0x12345678;};
    bool signedVerified=false;
    auto signedCheck=[&](uint32_t id){return signedVerified&&id==0x12345678;};
    assert(ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved)&&resolved.gamma[1]==0);
    mode=WorldSourceSign::Pwl;
    assert(ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved)&&resolved.gamma[1]==16);
    mode=WorldSourceSign::Signed;
    assert(!ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved));
    signedVerified=true;
    assert(ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved)&&resolved.signedSource[1]==16);
    external.known[1]=0;assert(!ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved));
    external.known[1]=32;external.signedSource[1]=32;
    assert(!ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved));
    external.signedSource[1]=0;bad=runs;bad[3].stage=1;bad[3].reg=1;
    assert(GetAuthoredPassNeeds(m,p,bad,needs));
    assert(!ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved));
    mode=WorldSourceSign::Linear;
    assert(ResolveAuthoredSigns(m,needs,external,sign,signedCheck,resolved)&&resolved.occupied[0]==2);
}
