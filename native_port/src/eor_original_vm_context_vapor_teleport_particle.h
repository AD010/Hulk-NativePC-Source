#pragma once
#include <bit>
#include <cstdint>
#include <concepts>
#include <initializer_list>
#include <optional>

namespace hulk::eor::source_fields {
// USA 822B4110 -> 823083B8. The three sound services are the original
// 82183E20, 8213CDF0 and 82130430 contracts. Keep their order and
// conditional admission; no fabricated audio playback or handle.
template<class Ops> void PlayOriginalVaporTeleportSound(std::uint32_t owner,std::uint32_t id,Ops& ops){
  if(!ops.ReadWord(0x82e67fb8u)||!id)return;
  const auto sound=ops.FindOriginalTeleportSound(id,0u);
  if(!sound)return;
  ops.PlayOriginalTeleportSound(sound,owner,0xffffffffu);
  ops.CommitOriginalTeleportSound(sound);
  (void)ops.ReadWord(sound);
}
// USA 82481ED0 (VaporGlobal::TeleportStartParticle). All 51 original
// request bytes are initialized in source order; +51 is untouched.
// Finite binary32 inputs/intermediates, RN-even. Distinct live 51-byte
// request scratch. Actual effect creation and sound services remain
// explicit boundaries; the original discards the created instance.
template<class Ops> void StartOriginalVaporTeleportParticle(std::uint32_t owner,std::uint32_t request,Ops& ops){
  using U=std::uint32_t;
  const auto zero=ops.ReadWord(0x820005a0u),id=ops.ReadWord(owner+1612u);
  for(U i:{16u,12u,8u})ops.WriteWord(request+i,zero);
  ops.WriteWord(request+40u,0xffffffffu);ops.WriteByte(request+48u,1u);ops.WriteWord(request,id);
  for(U i:{20u,24u,28u})ops.WriteWord(request+i,ops.ReadWord(0x82e3109cu+i-20u));
  for(U i:{4u,32u,36u})ops.WriteWord(request+i,0u);
  ops.WriteByte(request+49u,0u);const auto one=ops.ReadWord(0x82000428u);ops.WriteByte(request+50u,0u);ops.WriteWord(request+44u,one);
  const auto member=(ops.ReadWord(owner+16u)&0x40000000u)?0u:ops.ReadWord(owner+96u);
  ops.WriteWord(request+4u,member);ops.WriteByte(request+48u,1u);
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float x0=f(owner+128u),x1=f(owner+140u),y0=f(owner+132u),x=x0+x1;
  const float y1=f(owner+144u),z1=f(owner+148u),y=y1+y0,z0=f(owner+136u),z=z1+z0,half=f(0x82000a44u);
  ops.WriteWord(request+8u,std::bit_cast<U>(x*half));ops.WriteWord(request+12u,std::bit_cast<U>(y*half));ops.WriteWord(request+16u,std::bit_cast<U>(z*half));
  (void)ops.CreateOriginalEffect(request);
  PlayOriginalVaporTeleportSound(owner,ops.ReadWord(owner+1632u),ops);
}
template<class Ops> bool TryBuildOriginalContextVaporTeleportParticle(std::uint32_t method,std::uint32_t frame,std::uint32_t request,Ops& ops){
  if(method!=0x82115e10u&&method!=0x824855f8u)return false;
  StartOriginalVaporTeleportParticle(ops.ReadWord(frame+12u),request,ops);return true;
}
// Reuse the source-scratch reservation contract of the dizzy path without
// requiring its handle/registry services. Missing capability is no-op.
template<class Scratch,class Ops> bool TryBuildOriginalContextVaporParticleWithScratch(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x82115e10u&&method!=0x824855f8u)return false;
  if constexpr(requires(U a,Scratch s){
    {ops.AcquireOriginalEffectScratch()} -> std::same_as<std::optional<Scratch>>;
    ops.ReleaseOriginalEffectScratch(s);ops.ReadWord(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    {ops.CreateOriginalEffect(a)} -> std::convertible_to<U>;
    {ops.FindOriginalTeleportSound(a,a)} -> std::convertible_to<U>;
    ops.PlayOriginalTeleportSound(a,a,a);ops.CommitOriginalTeleportSound(a);
  }){
    const auto scratch=ops.AcquireOriginalEffectScratch();if(!scratch)return false;
    const auto handled=TryBuildOriginalContextVaporTeleportParticle(method,frame,scratch->request,ops);
    ops.ReleaseOriginalEffectScratch(*scratch);return handled;
  }else return false;
}
} // namespace hulk::eor::source_fields
