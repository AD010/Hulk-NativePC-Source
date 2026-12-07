#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulk::eor::source_fields {
struct OriginalContextTargetPosition {float x,y,z;};
// USA 8249ED98 (thunk 82116000). The private PPC output vector is
// returned by value, with no source-visible scratch writes. All three
// coordinate sources are original. Valid linked object required if set.
template<class Ops> OriginalContextTargetPosition ReadOriginalContextTargetPosition(std::uint32_t owner,Ops& ops){
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  if(ops.ReadByte(owner+216u)&2u){const float x=f(owner+756u),y=f(owner+760u),z=f(owner+764u);return {x,y,z};}
  if(const auto p=ops.ReadWord(owner+388u)){const float x=f(p+80u),y=f(p+84u),z=f(p+88u);return {x,y,z};}
  const float x0=f(owner+80u),dx=f(owner+64u);
  const float dy=f(owner+68u),y0=f(owner+84u);
  const float dz=f(owner+72u),z0=f(owner+88u);
  return {x0+dx,dy+y0,dz+z0};
}
// USA 824B50D0 (IsInRangedRange), 824B4FC0 (TooCloseForRanged).
// Five actual catalog records share these bodies. Finite binary32 inputs
// and intermediates, round-to-nearest-even, no fast-math/contraction.
// The original height gate is strict and only reads the maximum radius
// on success; too-close deliberately ignores height entirely.
template<class Ops> bool TryBuildOriginalContextRange(std::uint32_t method,std::uint32_t frame,Ops& ops){
  bool ranged;
  switch(method){
    case 0x824013d0u: case 0x8217ac60u:
    case 0x8244b070u: case 0x821639f0u:ranged=true;break;
    case 0x824013d8u: case 0x82130080u:
    case 0x8244b078u: case 0x82179b10u:
    case 0x8245eb38u: case 0x82170600u:ranged=false;break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u);
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  bool result=false;
  if(ranged){
    float dy=target.y-f(owner+84u);
    const float dx=target.x-f(owner+80u);
    const float z=f(owner+88u);
    const float zero=f(0x820005a0u);
    const float dz=target.z-z;
    if(dy<zero)dy=-dy;
    if(dy<f(0x82000ce8u)){
      const float xx=dx*dx;
      const float limit=f(owner+1364u);
      const float squared_limit=limit*limit;
      result=std::fma(dz,dz,xx)<squared_limit;
    }
  }else{
    const float dx=target.x-f(owner+80u);
    const float dz=target.z-f(owner+88u);
    const float limit=f(owner+1368u);
    const float squared_limit=limit*limit;
    const float xx=dx*dx;
    result=std::fma(dz,dz,xx)<squared_limit;
  }
  const auto attr=ops.ReadWord(frame+4u);
  ops.WriteByte(attr+12u,result);return true;
}
} // namespace hulk::eor::source_fields
