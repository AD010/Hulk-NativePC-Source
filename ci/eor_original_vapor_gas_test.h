#pragma once
#include "eor_original_vm_context_vapor_builders.h"
#include <cstdlib>
#include <map>

inline void TestOriginalVaporGas(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,refs;U next=0x10000u,created=0u,queries=0u,reserved=0u,released=0u,reads=0u,expected=0u;
    bool available=true,fail=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){++reads;return m.at(a);}
    U ReadHalf(U a){return ReadWord(a)>>16u;}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U AllocateVmValue(U n,U b){Check((n==44u&&b==44u)||(n==56u&&b==3u));if(n==44u&&fail)return 0u;const auto p=next;next+=128u;live[p]=n;return p;}
    void SetOwnerReference(U a,U v){if(ReadWord(a))Check(refs.at(a)==ReadWord(a));refs.erase(a);if(v)refs[a]=v;WriteWord(a,v);}
    U CallOriginalVaporGasWord(U f,U p){++queries;switch(f){case 0x1111u:Check(p==0x3000u);return 0x4000u;case 0x2222u:Check(p==0x4000u);return 0x5000u;case 0x3333u:Check(p==0x5000u);return 150u;case 0x4444u:Check(p==0x5000u);return 200u;default:std::abort();}}
    U CreateOriginalEffect(U p){Check(p==0x9000u&&ReadWord(p)==expected&&ReadWord(p+4u)==0x1234u&&ReadWord(p+32u)==0x3000u);
      Check(!ReadWord(p+8u)&&!ReadWord(p+12u)&&!ReadWord(p+16u)&&!ReadWord(p+20u)&&ReadWord(p+24u)==0x3f800000u&&!ReadWord(p+28u)&&!ReadWord(p+36u)&&ReadWord(p+40u)==0xffffffffu&&ReadWord(p+44u)==0x3f800000u);
      Check(!ReadByte(p+48u)&&!ReadByte(p+49u)&&ReadByte(p+50u)==1u&&ReadByte(p+51u)==0xabu);++created;return fail?0u:0x7000u;}
    std::optional<OriginalEffectScratch> AcquireOriginalEffectScratch(){if(!available)return std::nullopt;++reserved;return OriginalEffectScratch{0x8800u,0x8900u,0x9000u};}
    void ReleaseOriginalEffectScratch(OriginalEffectScratch s){Check(s.request==0x9000u);++released;}
  } o;
  const auto check=Ops::Check;constexpr U owner=0x3000u,slot=owner+1672u;
  o.m={{0x100cu,owner},{owner,0x6000u},{0x6000u+408u,0x1111u},{0x4000u,0x6100u},{0x6100u+92u,0x2222u},{0x5000u,0x6200u},{0x6200u+24u,0x3333u},{0x6200u+28u,0x4444u},
    {owner+1708u,1u},{owner+1696u,0u},{owner+1700u,1u},{owner+1704u,2u},{owner+16u,0u},{owner+20u,0x12345678u},{owner+96u,0x1234u},{owner+1592u,11u},{owner+1596u,22u},{owner+1600u,33u},{slot,0u},
    {0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x82000a44u,0x3f000000u},{0x820037ecu,0x40400000u},{0x82001224u,0x41000000u},{0x82e3109cu,0u},{0x82e310a0u,0x3f800000u},{0x82e310a4u,0u},{0x82e62ef4u,2u},{0x82e31088u,1u},{0x9033u,0xabu}};
  for(U i=32u;i<=88u;i+=4u)o.WriteWord(owner+i,0u);
  for(U i:{32u,52u,72u})o.WriteWord(owner+i,0x3f800000u);
  o.WriteWord(owner+80u,0x40000000u);o.WriteWord(owner+84u,0x40800000u);o.WriteWord(owner+88u,0xc0000000u);
  for(U type:{1u,2u}){
    o.expected=type==1u?33u:22u;
    check(TryBuildOriginalContextVapor(type==1u?0x8216dcb0u:0x824855f0u,0x1000u,o));
    const auto p=o.ReadWord(owner+328u),proxy=o.ReadWord(p+40u);
    check(o.ReadWord(owner+1676u)==type&&!o.ReadWord(owner+1680u)&&o.ReadWord(slot)==0x7000u&&o.refs.size()==1u);
    check(o.live.size()==2u&&o.live.at(p)==44u&&o.live.at(proxy)==56u&&o.ReadWord(p)==0x8207ceb8u&&o.ReadWord(p+4u)==owner&&o.ReadWord(p+8u)==6u);
    check(o.ReadWord(p+12u)==0x40000000u&&o.ReadWord(p+16u)==0x40e00000u&&o.ReadWord(p+20u)==0xc0000000u&&o.ReadWord(p+24u)==0x41000000u);
    check(o.ReadWord(proxy)==0x82068d14u&&o.ReadWord(proxy+4u)==0x82068d04u&&o.ReadWord(proxy+44u)==0x12345678u&&o.ReadWord(proxy+52u)==0x3f800000u);
    // Stand-in cleanup, not the original component destruction path.
    o.live.erase(proxy);o.live.erase(p);o.WriteWord(owner+328u,0u);
  }
  check(o.queries==5u&&o.created==2u&&!o.ReadWord(owner+1708u)&&o.ReadWord(0x82e31088u)==1u);
  // Explicit failure of the first allocation: effect reference is still
  // updated, component is set to null, and no second allocation occurs.
  o.fail=true;o.WriteWord(owner+1708u,1u);o.expected=33u;
  check(TryBuildOriginalContextVapor(0x824855f0u,0x1000u,o)&&!o.ReadWord(owner+328u)&&!o.ReadWord(slot)&&o.refs.empty()&&o.live.empty());
  // Exhaustively check original permutation for the initial seed, and
  // advance cursor using the original shared generator twice.
  o.WriteWord(owner+1708u,0u);const U first=1u*0x41c64e6fu+0x303bu,second=first*0x41c64e6fu+0x303bu;
  (void)ChooseOriginalVaporGas(owner,o);check(o.ReadWord(0x82e31088u)==second);
  check(o.ReadWord(owner+1696u+4u*((first>>16u&32767u)%3u))==0u);
  check(o.reserved==3u&&o.released==3u);o.available=false;const auto reads=o.reads;
  check(!TryBuildOriginalContextVapor(0x824855f0u,0x1000u,o)&&!TryBuildOriginalContextVapor(0x824855f4u,0x1000u,o)&&o.reads==reads);
  struct Missing{U ReadWord(U){std::abort();}} missing;
  check(!TryBuildOriginalContextVapor(0x824855f0u,0x1000u,missing));
}
