#pragma once
#include "eor_original_vm_context_vapor_builders.h"
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextVaporDizzy(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  constexpr U frame=0x1000u,owner=0x2000u,result=0x5000u,temp=0x5100u,request=0x5200u;
  constexpr U slot=owner+1816u;
  struct Ops{
    std::map<U,U> bytes,refs;U created=0u,attached=0u,reserved=0u,released=0u,effect=0u,reads=0u;
    bool available=true;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){++reads;return bytes.at(a);}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    void SetOwnerReference(U a,U v){ResetOwnerReference(a);if(v)refs[a]=v;WriteWord(a,v);}
    void ResetOwnerReference(U a){const auto v=ReadWord(a);if(v)Check(refs.at(a)==v);refs.erase(a);WriteWord(a,0u);}
    U CreateOriginalEffect(U a){
      Check(a==request&&ReadWord(a)==0x1357u&&ReadWord(a+4u)==0x6000u&&ReadWord(a+8u)==0u&&ReadWord(a+12u)==0u&&ReadWord(a+16u)==0u);
      Check(ReadWord(a+20u)==0u&&ReadWord(a+24u)==0x3f800000u&&ReadWord(a+28u)==0u);
      Check(ReadWord(a+32u)==owner&&ReadWord(a+36u)==HashOriginalScriptMessageName(0x8203cbe0u,*this)&&ReadWord(a+40u)==0xffffffffu&&ReadWord(a+44u)==0x3f800000u);
      Check(ReadByte(a+48u)==0u&&ReadByte(a+49u)==1u&&ReadByte(a+50u)==0u&&ReadByte(a+51u)==0xabu);++created;return effect;
    }
    void AttachOriginalEffect(U p,U a){Check(p==temp&&a==request&&ReadWord(p+4u)==effect&&effect);WriteWord(p+8u,0x12345678u);++attached;}
    std::optional<OriginalEffectScratch> AcquireOriginalEffectScratch(){if(!available)return std::nullopt;++reserved;return OriginalEffectScratch{result,temp,request};}
    void ReleaseOriginalEffectScratch(OriginalEffectScratch s){Check(s.result==result&&s.temp==temp&&s.request==request&&!ReadWord(result+4u)&&!ReadWord(temp+4u));++released;}
  } o;
  const auto check=Ops::Check;
  for(U i=0;i<256u;++i){U crc=i;for(U j=0;j<8u;++j)crc=(crc>>1u)^((crc&1u)?0xedb88320u:0u);o.WriteWord(0x82e30c68u+4u*i,crc);}
  constexpr char name[]="DizzyParticleHotPoint";
  for(U i=0;i<sizeof name;++i)o.WriteByte(0x8203cbe0u+i,static_cast<U>(name[i]));
  o.WriteWord(frame+12u,owner);o.WriteWord(owner+1568u,0x3000u);o.WriteWord(owner+1572u,0x10u);
  o.WriteWord(0x3000u+28u,0x4001u);o.WriteWord(0x4010u+128u,0x40a00000u);o.WriteWord(0x4010u+132u,17u);
  o.WriteWord(owner+16u,0u);o.WriteWord(owner+96u,0x6000u);
  o.WriteWord(0x820005a0u,0u);o.WriteWord(0x82000428u,0x3f800000u);
  o.WriteWord(0x82e3109cu,0u);o.WriteWord(0x82e310a0u,0x3f800000u);o.WriteWord(0x82e310a4u,0u);
  o.WriteWord(owner+1812u,0x820173bcu);o.WriteWord(slot,0u);
  o.SetOwnerReference(slot,0x7000u);
  for(U i=0;i<52u;++i)o.WriteByte(request+i,0xabu);
  for(U i=0;i<3u;++i){
    o.WriteWord(owner+1620u,i==2u?0u:0x1357u);o.effect=i?0u:0x7100u;
    o.WriteWord(temp+8u,0xfeedfaceu);o.WriteWord(result+8u,0xdeadbeefu);
    check(TryBuildOriginalContextVapor(i&1u?0x82169d40u:0x82485598u,frame,o));
    check(o.ReadWord(owner+1392u)==0x40a00000u&&o.ReadWord(owner+1396u)==17u);
    check(o.ReadWord(owner+1812u)==0x820173bcu&&o.ReadWord(slot)==o.effect&&o.ReadWord(slot+4u)==(i?0xfeedfaceu:0x12345678u));
    check(o.refs.size()==(i?0u:1u)&&(!i?o.refs.at(slot)==o.effect:true));
    check(o.ReadWord(temp)==0x820173bcu&&o.ReadWord(result)==0x820173bcu);
  }
  check(o.created==2u&&o.attached==1u&&o.reserved==3u&&o.released==3u);
  o.available=false;const auto prior=o.reads;
  check(!TryBuildOriginalContextVapor(0x82485598u,frame,o)&&!TryBuildOriginalContextVapor(0x824855a0u,frame,o)&&o.reads==prior&&o.reserved==3u);
  struct Missing{U ReadWord(U){std::abort();}}missing;
  check(!TryBuildOriginalContextVapor(0x82485598u,frame,missing));
}
