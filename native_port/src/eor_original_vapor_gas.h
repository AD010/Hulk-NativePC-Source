#pragma once
#include "eor_original_vm_context_chatter_builders.h"
#include <bit>
#include <cmath>
#include <concepts>
#include <initializer_list>
#include <optional>

namespace hulk::eor::source_fields {
// USA 82481CD8. Shared RNG produces a three-entry permutation only when
// the cursor is zero. Try at most three entries, advancing even on miss.
// The original returns the last tested entry when none passes admission.
// Cursor must be 0..2. Virtual408/92/24/28 must refer to live objects.
template<class Ops> std::uint32_t ChooseOriginalVaporGas(std::uint32_t owner,Ops& ops){
  using U=std::uint32_t;
  if(!ops.ReadWord(owner+1708u)){
    const U first=NextOriginalContextChatterRandom(ops),second=NextOriginalContextChatterRandom(ops);
    const U even=(second%2u)==0u;
    ops.WriteWord(owner+1696u+4u*(first%3u),0u);
    ops.WriteWord(owner+1696u+4u*((first+even+1u)%3u),2u);
    ops.WriteWord(owner+1696u+4u*((first+(even^1u)+1u)%3u),1u);
  }
  const float half=std::bit_cast<float>(ops.ReadWord(0x82000a44u));
  const auto query=[&](U p,U off){return static_cast<U>(ops.CallOriginalVaporGasWord(ops.ReadWord(ops.ReadWord(p)+off),p));};
  U type=0u;
  for(U i=0;i<3u;++i){
    const U cursor=ops.ReadWord(owner+1708u);type=ops.ReadWord(owner+1696u+4u*cursor);
    ops.WriteWord(owner+1708u,(cursor+1u)%3u);
    if(!type)break;
    if(type==2u){
      U health=0u;if(query(owner,408u))health=query(query(owner,408u),92u);
      if(health){
        const float value=static_cast<float>(std::bit_cast<std::int32_t>(query(health,24u)));
        const float maximum=static_cast<float>(std::bit_cast<std::int32_t>(query(health,28u)));
        if(!(value/maximum<half))break;
      }
    }else if(type==1u&&std::bit_cast<std::int32_t>(ops.ReadWord(0x82e62ef4u))>1)break;
  }
  return type;
}
// USA 82609F18 and nested825D2C40, specialized 56-byte proxy ctor.
// Preserve untouched +36 and +9..11 bytes, including initial base vtables.
template<class Ops> void InitializeOriginalVaporGasProxy(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x82001288u);ops.WriteByte(p+8u,0u);ops.WriteWord(p+4u,0x82063d70u);
  ops.WriteWord(p+24u,1u);ops.WriteWord(p,0x82068d14u);
  const auto one=ops.ReadWord(0x82000428u);ops.WriteWord(p+4u,0x82068d04u);
  const auto zero=ops.ReadWord(0x820005a0u);
  for(auto i:{12u,16u,20u,40u,44u,48u})ops.WriteWord(p+i,0u);
  ops.WriteWord(p+52u,one);ops.WriteWord(p+32u,zero);ops.WriteWord(p+28u,zero);
}
// USA 82730AB8. Preserve the exact mixed product/FMA order of each lane.
// Finite binary32 values, RN-even; no implicit contraction or fast-math.
template<class Ops> void UpdateOriginalVaporGasPosition(std::uint32_t p,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float x){ops.WriteWord(a,std::bit_cast<U>(x));};
  const auto owner=ops.ReadWord(p+4u);
  for(U i=0;i<12u;i+=4u)ops.WriteWord(p+12u+i,ops.ReadWord(owner+80u+i));
  const float z=f(p+36u),ax=f(owner+64u),y=f(p+32u),xz=ax*z;
  const float by=f(owner+52u),bz=f(owner+56u),y1=by*y,y2=bz*y;
  const float bx=f(owner+48u),x=f(p+28u),cy=f(owner+36u),cz=f(owner+40u),cx=f(owner+32u),ay=f(owner+68u),az=f(owner+72u);
  const float s=std::fma(bx,y,xz),ox=f(p+12u),oy=f(p+16u),t=std::fma(cy,x,y1),oz=f(p+20u);
  const float u=std::fma(cz,x,y2),rx=std::fma(cx,x,s),ry=std::fma(ay,z,t),rz=std::fma(az,z,u);
  w(p+12u,ox+rx);w(p+16u,ry+oy);w(p+20u,rz+oz);
}
// USA 82730B68, called with private vector (0, global820037EC, 0)
// and f1 from82001224. Original 56/3 proxy allocation must succeed.
// The initial 44/44 allocation may fail; the caller preserves that path.
template<class Ops> void InitializeOriginalVaporGasComponent(std::uint32_t p,std::uint32_t owner,std::uint32_t x,std::uint32_t y,std::uint32_t z,float radius,Ops& ops){
  ops.WriteWord(p+4u,owner);ops.WriteWord(p+8u,6u);
  const auto zero=ops.ReadWord(0x820005a0u);
  ops.WriteWord(p,0x8207ceb8u);ops.WriteWord(p+40u,0u);
  for(auto i:{20u,16u,12u})ops.WriteWord(p+i,zero);
  if(radius<std::bit_cast<float>(zero))radius=-radius;
  ops.WriteWord(p+24u,std::bit_cast<std::uint32_t>(radius));
  ops.WriteWord(p+28u,x);ops.WriteWord(p+32u,y);ops.WriteWord(p+36u,z);
  UpdateOriginalVaporGasPosition(p,ops);
  const auto proxy=ops.AllocateVmValue(56u,3u);
  if(proxy)InitializeOriginalVaporGasProxy(proxy,ops);
  ops.WriteWord(p+40u,proxy);
  const auto flags=ops.ReadWord(owner+20u),old=ops.ReadWord(proxy+44u);
  ops.WriteWord(proxy+44u,old|flags);
}
// USA 824821E0. Request scratch is a separate live 51-byte source region.
// The effect creation and registry are original external ABI boundaries.
// No extra descriptor registration, no silent cleanup of previous component.
template<class Ops> void StartOriginalVaporGas(std::uint32_t owner,std::uint32_t req,Ops& ops){
  using U=std::uint32_t;
  const auto type=ChooseOriginalVaporGas(owner,ops);ops.WriteWord(owner+1676u,type);
  const auto zero=ops.ReadWord(0x820005a0u);ops.WriteWord(owner+1680u,zero);
  ops.WriteWord(req,0u);ops.WriteWord(req+16u,zero);ops.WriteWord(req+4u,0u);
  ops.WriteWord(req+12u,zero);ops.WriteWord(req+32u,0u);ops.WriteWord(req+8u,zero);ops.WriteWord(req+36u,0u);
  ops.WriteWord(req+44u,ops.ReadWord(0x82000428u));ops.WriteByte(req+48u,1u);ops.WriteByte(req+49u,0u);ops.WriteByte(req+50u,0u);
  ops.WriteWord(req+40u,0xffffffffu);
  for(U i:{20u,24u,28u})ops.WriteWord(req+i,ops.ReadWord(0x82e3109cu+i-20u));
  if(type<3u)ops.WriteWord(req,ops.ReadWord(owner+(type==0u?1592u:type==1u?1600u:1596u)));
  const auto member=(ops.ReadWord(owner+16u)&0x40000000u)?0u:ops.ReadWord(owner+96u);
  ops.WriteWord(req+4u,member);ops.WriteByte(req+48u,0u);ops.WriteWord(req+32u,owner);ops.WriteByte(req+50u,1u);
  ops.SetOwnerReference(owner+1672u,ops.CreateOriginalEffect(req));
  const auto p=ops.AllocateVmValue(44u,44u);
  if(p){
    const auto y=ops.ReadWord(0x820037ecu);const auto radius=std::bit_cast<float>(ops.ReadWord(0x82001224u));
    InitializeOriginalVaporGasComponent(p,owner,zero,y,zero,radius,ops);
  }
  ops.WriteWord(owner+328u,p);
}
template<class Ops> bool TryBuildOriginalContextVaporGas(std::uint32_t method,std::uint32_t frame,std::uint32_t req,Ops& ops){
  if(method!=0x8216dcb0u&&method!=0x824855f0u)return false;
  StartOriginalVaporGas(ops.ReadWord(frame+12u),req,ops);return true;
}
template<class Scratch,class Ops> bool TryBuildOriginalContextVaporGasWithScratch(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x8216dcb0u&&method!=0x824855f0u)return false;
  if constexpr(requires(U a,Scratch s){
    {ops.AcquireOriginalEffectScratch()} -> std::same_as<std::optional<Scratch>>;
    ops.ReleaseOriginalEffectScratch(s);ops.ReadWord(a);ops.ReadHalf(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    {ops.CallOriginalVaporGasWord(a,a)} -> std::convertible_to<U>;
    {ops.CreateOriginalEffect(a)} -> std::convertible_to<U>;
    ops.SetOwnerReference(a,a);{ops.AllocateVmValue(a,a)} -> std::convertible_to<U>;
  }){
    const auto s=ops.AcquireOriginalEffectScratch();if(!s)return false;
    const auto handled=TryBuildOriginalContextVaporGas(method,frame,s->request,ops);
    ops.ReleaseOriginalEffectScratch(*s);return handled;
  }else return false;
}
} // namespace hulk::eor::source_fields
