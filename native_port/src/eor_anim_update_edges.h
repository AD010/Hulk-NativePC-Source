#pragma once
#include <bit>
#include <cstdint>

namespace hulk::eor::shared_anim {
struct OriginalTrackUpdatePrelude {
  bool proceed=false,has_resource=false,emit_events=false,has_motion=false;
  float weight=0.f;
  // Original r22/r20 captured before sample callbacks mutate live fields.
  std::uint32_t translation_axes=0,angle_channel=0;
};
// USA 825F4B5C..825F4C74. Update age before weight transition. Only
// the nonzero transition-mode path checks activity after the call.
// Weight update remains a backend boundary here; it may change fields.
template<class Ops> OriginalTrackUpdatePrelude BeginOriginalTrackUpdate(
    std::uint32_t owner,std::uint32_t track,float step,Ops& ops,std::uint32_t local=0u) {
  const auto load=[&](std::uint32_t address){return std::bit_cast<float>(ops.ReadWord(address));};
  const auto mode=ops.ReadByte(track+204u);
  ops.WriteWord(track+80u,std::bit_cast<std::uint32_t>(step+load(track+80u)));
  if(local)ops.WriteWord(local,0u);
  if(mode){ops.UpdateWeight(owner,track);if(!ops.ReadByte(track+210u))return {};}
  float weight=load(track+100u);
  if(!ops.ReadByte(owner+84u) && weight!=0.f &&
      (ops.ReadByte(track+206u) || ops.ReadWord(track+168u) || ops.ReadByte(track+48u)) &&
      !(ops.ReadWord(track+8u)&0x900u)) {
    weight=1.f;ops.WriteByte(owner+84u,1u);
  }
  const auto resource=ops.ReadWord(track+168u);
  if(!resource)return {true,false,false,false,weight};
  const bool emit=ops.ReadByte(owner+144u) && weight>0.f && ops.ReadByte(track+209u) && ops.ReadWord(resource+180u)!=0u;
  const auto flags=ops.ReadWord(track+8u);
  const auto angle=ops.ReadByte(track+12u);
  const auto axes=flags&7u;
  return {true,true,emit,axes!=0u || angle!=0u,weight,axes,angle};
}
struct OriginalTrackBlendWeights {
  float effective,translation,rotation;
  bool replace_translation,replace_rotation;
};
// USA 825F52D4..825F537C. Cache current frame, multiply optional
// weights in the observed order, and select independent overrides.
template<class Ops> OriginalTrackBlendWeights PrepareOriginalTrackBlendWeights(
    std::uint32_t owner,std::uint32_t track,float weight,Ops& ops) {
  const auto load=[&](std::uint32_t address){return std::bit_cast<float>(ops.ReadWord(address));};
  const auto multiplier=ops.ReadWord(track+200u);
  ops.WriteWord(track+88u,ops.ReadWord(track+84u));
  if(multiplier)weight*=load(multiplier);
  if(const auto shared=ops.ReadWord(owner+76u))weight=load(shared)*weight;
  const bool special=(ops.ReadWord(track+8u)&0x900u)!=0u;
  const bool force_translation=ops.ReadByte(track+207u)!=0u;
  const bool force_rotation=ops.ReadByte(track+208u)!=0u;
  return {weight,force_translation?1.f:weight,force_rotation?1.f:weight,
      !special||force_translation,!special||force_rotation};
}
// USA 825F5778..825F57A0. Only the disabled null-resource path enters
// here. The callback may alter fields used by the common tail.
template<class Ops> void InvokeOriginalTrackCallback(std::uint32_t owner,
    std::uint32_t track,std::uint32_t translation,std::uint32_t rotation,
    Ops& ops) {
  if(const auto callback=ops.ReadWord(track+52u))
    ops.CallTrackCallback(callback,ops.ReadWord(track+60u),track,
        ops.ReadWord(owner+28u),translation,rotation);
}
// USA 825F57A0..825F57F4, shared by resource and null-resource paths.
// Never invoke the +52 callback from this common tail.
template<class Ops> void UpdateOriginalTrackPersistentWeights(std::uint32_t owner,
    std::uint32_t track,float weight,Ops& ops) {
  const auto flags=ops.ReadWord(track+8u);
  if((flags&0x800u) && !(flags&0x100u)) {
    const float angular=ops.ReadByte(track+208u)?1.f:
        std::bit_cast<float>(ops.ReadWord(owner+136u))+weight;
    ops.WriteWord(owner+136u,std::bit_cast<std::uint32_t>(angular));
    const float linear=ops.ReadByte(track+207u)?1.f:
        weight+std::bit_cast<float>(ops.ReadWord(owner+140u));
    ops.WriteWord(owner+140u,std::bit_cast<std::uint32_t>(linear));
  }
}
// Compatibility entry for the exact callback path, not the common tail.
template<class Ops> void FinishOriginalTrackUpdate(std::uint32_t owner,
    std::uint32_t track,std::uint32_t translation,std::uint32_t rotation,
    float weight,Ops& ops) {
  InvokeOriginalTrackCallback(owner,track,translation,rotation,ops);
  UpdateOriginalTrackPersistentWeights(owner,track,weight,ops);
}
} // namespace hulk::eor::shared_anim
