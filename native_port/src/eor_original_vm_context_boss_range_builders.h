#pragma once
#include "eor_original_vm_context_range_builders.h"

namespace hulk::eor::source_fields {
// USA 824857C0/8248ED18/8249AE80. The signed vertical correction
// is obtained from virtual580 before the strict height gate. Only on
// success query virtual576 twice; the result is their product, not a
// cached square. The original reloads vtable and frame result pointer.
template<class Ops> void BuildOriginalContextBossRange(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u);
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const auto vt=ops.ReadWord(owner);
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float x=f(owner+80u),y=f(owner+84u),z=f(owner+88u);
  const float dx=target.x-x,dy=target.y-y,dz=target.z-z;
  float height=std::bit_cast<float>(ops.CallContextBossFloatBits(ops.ReadWord(vt+580u),owner))+dy;
  if(height<f(0x820005a0u))height=-height;
  bool result=false;
  if(height<f(0x82001228u)){
    const auto vtable=ops.ReadWord(owner);
    const float squared=std::fma(dx,dx,dz*dz);
    const float first=std::bit_cast<float>(ops.CallContextBossFloatBits(ops.ReadWord(vtable+576u),owner));
    const float second=std::bit_cast<float>(ops.CallContextBossFloatBits(ops.ReadWord(ops.ReadWord(owner)+576u),owner));
    result=squared<first*second;
  }
  ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);
}
// USA 824858E8/8248EE40/8249AFA8 with 821B8C28 normalization.
// Capture forward vector before resolving target. Timer >0 short-circuits.
// Zero-length vector must not divide by zero. Finite binary32 inputs and
// intermediates, round-to-nearest-even, no fast-math/implicit contraction.
template<class Ops> void BuildOriginalContextBossReady(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u);
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float zero=f(0x820005a0u),timer=f(owner+1420u);
  bool result=false;
  if(!(timer>zero)){
    const float fx=f(owner+64u),fy=f(owner+68u),fz=f(owner+72u);
    const auto target=ReadOriginalContextTargetPosition(owner,ops);
    const float x=f(owner+80u),z=f(owner+88u),y=f(owner+84u);
    float dx=target.x-x,dy=target.y-y,dz=target.z-z;
    const float norm_zero=f(0x820005a0u);
    const float length=std::sqrt(std::fma(dz,dz,std::fma(dx,dx,dy*dy)));
    if(length!=norm_zero){const float scale=f(0x82000428u)/length;dx*=scale;dy*=scale;dz*=scale;}
    const float threshold=f(owner+1416u);
    result=std::fma(dx,fx,std::fma(dz,fz,dy*fy))>threshold;
  }
  ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);
}
template<class Ops> bool TryBuildOriginalContextBossRange(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x824857c0u: case 0x8214aaf0u:
    case 0x8248ed18u: case 0x8215bb40u:
    case 0x8249ae80u: case 0x82154640u:
      if constexpr(requires(U a){ops.CallContextBossFloatBits(a,a);}){BuildOriginalContextBossRange(frame,ops);return true;}else return false;
    case 0x824858e8u: case 0x82148920u:
    case 0x8248ee40u: case 0x82161ea0u:
    case 0x8249afa8u: case 0x8211f800u:BuildOriginalContextBossReady(frame,ops);return true;
    default:return false;
  }
}
} // namespace hulk::eor::source_fields
