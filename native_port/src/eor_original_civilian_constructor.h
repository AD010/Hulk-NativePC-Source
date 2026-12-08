#pragma once
#include "eor_original_pushover_attachment.h"
#include "eor_original_vm_context_chatter_builders.h"
#include "eor_original_vapor_gas.h"
#include <bit>
#include <cstdint>
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 8224EF18. The strict comparison preserves first-minimum ties.
// If every counter is >=100 the original selects slot zero; byte wraps.
template<class Ops> void SelectOriginalCivilianAppearance(std::uint32_t p,Ops& ops){
  using U=std::uint32_t;
  const auto select=[&](U base,U count,U out){
    U best=0u,minimum=100u;
    for(U i=0;i<count;++i){const U v=ops.ReadByte(base+i);if(v<minimum){minimum=v;best=i;}}
    ops.WriteByte(base+best,(ops.ReadByte(base+best)+1u)&255u);ops.WriteWord(p+out,best);
  };
  select(0x82e4fce0u,5u,840u);select(0x82e4fcd8u,5u,844u);select(0x82e4fcd0u,3u,848u);
}
// USA 82256420 and RNG826BCFA0. Positive limits 5/5/3 at this caller.
template<class Ops> void InitializeOriginalCivilianRandomIndex(std::uint32_t p,std::uint32_t limit,Ops& ops){
  const auto random=NextOriginalContextChatterRandom(ops);
  const float scale=std::bit_cast<float>(ops.ReadWord(0x8204aa44u));
  const float fraction=static_cast<float>(random)*scale;
  ops.WriteWord(p,static_cast<std::uint32_t>(fraction*static_cast<float>(std::bit_cast<std::int32_t>(limit))));
}
// USA 82214260/826FB2A0/82362180. Exact initialized fields; leave padding.
template<class Ops> void InitializeOriginalCivilianEmbedded192(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x820033f8u);for(auto i:{4u,8u,12u})ops.WriteWord(p+i,0u);
}
template<class Ops> void InitializeOriginalCivilianEmbedded632(std::uint32_t p,Ops& ops){
  for(auto i:{0u,4u,8u,16u,12u,20u,24u,28u,32u,36u,40u,44u})ops.WriteWord(p+i,0u);
  ops.WriteWord(p+48u,0xffffffffu);ops.WriteByte(p+52u,0u);
  for(auto i:{56u,60u,64u,72u,68u})ops.WriteWord(p+i,0u);
}
template<class Ops> void InitializeOriginalCivilianEmbedded1036(std::uint32_t p,Ops& ops){
  for(std::uint32_t i=0;i<60u;i+=4u)ops.WriteWord(p+i,0u);
  const auto zero=ops.ReadWord(0x820005a0u);for(auto i:{20u,16u,12u})ops.WriteWord(p+i,zero);
  const auto one=ops.ReadWord(0x82000428u);ops.WriteWord(p+24u,one);
  for(auto i:{48u,44u,40u})ops.WriteWord(p+i,zero);
  ops.WriteWord(p+52u,one);
}
// USA 823621E8. Explicit services 8212B100/8214FF80, not guessed
// registration behavior. Optional virtual24 receives the component address.
template<class Ops> void InitializeOriginalCivilianEmbedded208(std::uint32_t p,Ops& ops){
  const auto zero=ops.ReadWord(0x820005a0u);ops.WriteWord(p+12u,zero);ops.WriteWord(p,0x82025790u);
  ops.WriteWord(p+16u,zero);ops.WriteByte(p+8u,1u);ops.WriteWord(p+4u,0xffffffffu);
  if(!(ops.CallCivilianComponentGate(ops.ReadWord(0x82e680c0u))&255u)){
    if(const auto manager=ops.ReadWord(0x82e5aa94u))if(const auto service=ops.ResolveCivilianComponentService(manager))
      ops.CallCivilianComponentVirtual(ops.ReadWord(ops.ReadWord(service)+24u),service,p);
  }
}
// USA 825F3D20/826B1838, private animation state constructor.
template<class Ops> void InitializeOriginalCivilianAnimationState(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x82068670u);ops.WriteWord(p+28u,0u);
  for(auto i:{48u,52u,56u,60u,64u,160u})ops.WriteWord(p+i,0u);
  ops.WriteByte(p+86u,0u);ops.WriteWord(p+76u,0u);
  const auto one=ops.ReadWord(0x82000428u);ops.WriteWord(p+68u,one);ops.WriteByte(p+87u,1u);ops.WriteWord(p+72u,one);ops.WriteByte(p+85u,1u);
  ops.WriteWord(p+80u,0u);ops.WriteWord(p+152u,0u);
  const auto zero=ops.ReadWord(0x820005a0u);
  for(auto i:{4u,16u,8u,12u})ops.WriteWord(p+i,0u);
  for(auto i:{44u,40u,36u,32u})ops.WriteWord(p+i,0xffffffffu);
  ops.WriteWord(p+24u,0u);ops.WriteWord(p+20u,0u);ops.WriteByte(p+144u,1u);ops.WriteWord(p+148u,0u);
  for(auto i:{112u,116u,120u,124u,128u,132u})ops.WriteWord(p+i,zero);
}
// USA 82709350/825CBAD0. Fresh animation object, no resource attached.
template<class Ops> void InitializeOriginalCivilianAnimation(std::uint32_t p,std::uint32_t owner,Ops& ops){
  ops.WriteWord(p+4u,owner);ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x82063888u);
  ops.WriteWord(p+16u,0u);ops.WriteWord(p,0x82075508u);ops.WriteWord(p+20u,0u);ops.WriteByte(p+44u,0u);
  InitializeOriginalCivilianAnimationState(p+48u,ops);
  ops.WriteWord(p+212u,0u);ops.WriteWord(p+216u,0u);const auto zero=ops.ReadWord(0x820005a0u);
  ops.WriteWord(p+220u,0xffffffffu);for(auto i:{240u,244u,252u,248u})ops.WriteWord(p+i,0u);
  ops.WriteWord(p+304u,zero);ops.WriteByte(p+256u,0u);ops.WriteByte(p+257u,1u);
  ops.WriteWord(p+28u,0u);ops.WriteWord(p+32u,0u);ops.WriteWord(p+12u,0xffffffffu);
}
// USA 82715A50, specialization to fresh 82709350 state, radius 1.0.
// Virtual20=82715810, animation virtual48=827086A8 returns fresh +216=0.
// The alternate linked-resource transform (82A06B5C) is unreachable for
// this constructor; 826C5188 returns immediately at unit radius.
// Exact USA vtable identities and immutable unit constant required.
template<class Ops> void InitializeOriginalCivilianFreshPhysics(std::uint32_t p,std::uint32_t owner,std::uint32_t animation,std::uint32_t radius,Ops& ops){
  ops.WriteWord(p+4u,owner);ops.WriteWord(p+8u,5u);const auto zero=ops.ReadWord(0x820005a0u);
  ops.WriteWord(p+12u,0u);ops.WriteWord(p,0x82076e30u);ops.WriteWord(p+44u,0u);
  // Original argument is the verified constant +1, not an arbitrary radius.
  ops.WriteWord(p+40u,radius);ops.WriteWord(p+12u,animation);
  (void)ops.ReadWord(0x82076e30u+20u);
  const auto a=ops.ReadWord(p+12u);(void)ops.ReadWord(ops.ReadWord(a)+48u);(void)ops.ReadWord(a+216u);
  const auto body=ops.ReadWord(p+4u);
  for(auto i:{0u,4u,8u})ops.WriteWord(p+28u+i,ops.ReadWord(body+80u+i));
  const auto body2=ops.ReadWord(p+4u);
  for(auto i:{0u,4u,8u})ops.WriteWord(p+16u+i,ops.ReadWord(body2+80u+i));
  (void)ops.ReadWord(p+40u);(void)ops.ReadWord(0x82000428u);
  const auto proxy=ops.AllocateVmValue(56u,3u);
  if(proxy)InitializeOriginalVaporGasProxy(proxy,ops);
  ops.WriteWord(p+44u,proxy);const auto flags=ops.ReadWord(owner+20u),previous=ops.ReadWord(proxy+44u);
  ops.WriteWord(proxy+44u,flags|previous);(void)zero;
}
// USA 8224F610, 1104-byte object. Fresh physics specialization only.
// Original proxy allocation must succeed; component services are explicit.
template<class Ops> std::uint32_t InitializeOriginalCivilian(std::uint32_t p,Ops& ops){
  InitializeOriginalObjectBase(p,ops);
  ops.WriteWord(p+176u,0x820012fcu);ops.WriteWord(p+180u,0x82001328u);ops.WriteWord(p+184u,0x82001418u);ops.WriteWord(p+188u,0u);
  InitializeOriginalCivilianEmbedded192(p+192u,ops);InitializeOriginalCivilianEmbedded208(p+208u,ops);
  ops.WriteWord(p,0x82008cc0u);ops.WriteWord(p+8u,0x82008cb0u);ops.WriteWord(p+176u,0x82008ca0u);ops.WriteWord(p+180u,0x82008c84u);
  ops.WriteWord(p+184u,0x82008c48u);ops.WriteWord(p+192u,0x82008c30u);ops.WriteWord(p+208u,0x82008c1cu);
  for(auto i:{228u,232u,236u,240u,244u})ops.WriteWord(p+i,0u);
  InitializeOriginalCivilianAnimation(p+256u,p,ops);
  InitializeOriginalCivilianFreshPhysics(p+580u,p,p+256u,ops.ReadWord(0x82000428u),ops);
  ops.WriteWord(p+628u,0u);InitializeOriginalCivilianEmbedded632(p+632u,ops);
  ops.WriteByte(p+724u,0u);ops.WriteWord(p+752u,0u);ops.WriteWord(p+760u,0u);ops.WriteByte(p+768u,0u);
  const auto zero=ops.ReadWord(0x820005a0u);
  ops.WriteWord(p+712u,zero);ops.WriteWord(p+708u,1u);ops.WriteWord(p+716u,zero);ops.WriteByte(p+769u,0u);
  ops.WriteWord(p+720u,zero);ops.WriteWord(p+756u,zero);ops.WriteWord(p+764u,zero);ops.WriteWord(p+772u,0u);
  for(auto i:{784u,780u,776u})ops.WriteWord(p+i,zero);
  ops.WriteByte(p+788u,0u);ops.WriteWord(p+792u,0u);ops.WriteByte(p+812u,5u);ops.WriteWord(p+828u,0u);ops.WriteByte(p+832u,0u);ops.WriteWord(p+836u,0u);
  InitializeOriginalCivilianRandomIndex(p+840u,5u,ops);InitializeOriginalCivilianRandomIndex(p+844u,5u,ops);InitializeOriginalCivilianRandomIndex(p+848u,3u,ops);
  ops.WriteByte(p+1032u,0u);InitializeOriginalCivilianEmbedded1036(p+1036u,ops);
  ops.WriteWord(p+220u,ops.ReadWord(0x82001538u));SelectOriginalCivilianAppearance(p,ops);return p;
}
} // namespace hulk::eor::source_fields
