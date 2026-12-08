#pragma once
#include "eor_original_vm_context_range_builders.h"

namespace hulk::eor::source_fields {
// USA 826B0918 with a null output parameter. Read each key once.
template<class Ops> std::uint32_t FindOriginalSpatialNode(std::uint32_t table,std::uint32_t id,Ops& ops){
  auto node=ops.ReadWord(table+4u);
  while(node){const auto key=ops.ReadWord(node+20u);if(key==id)return node;node=ops.ReadWord(node+(id>key?4u:0u));}
  return 0u;
}
// USA 822B5B78 and 825F12D8. A successful first lookup triggers a
// second lookup with a reloaded animation key. Only the second reads payload.
template<class Ops> float ReadOriginalSpatialAnimation(std::uint32_t owner,Ops& ops){
  const auto p=ops.ReadWord(owner+340u);
  const auto manager=ops.CallSpatialWord(ops.ReadWord(ops.ReadWord(p)+80u),p);
  if(FindOriginalSpatialNode(manager+48u,ops.ReadWord(owner+376u),ops)){
    const auto node=FindOriginalSpatialNode(manager+48u,ops.ReadWord(owner+376u),ops);
    if(node)return std::bit_cast<float>(ops.ReadWord(ops.ReadWord(node+24u)+84u));
  }
  return std::bit_cast<float>(ops.ReadWord(0x820005a0u));
}
// USA 8249EE08: center of the original bounds, distinct from position
// resolver 8249ED98. Preserve original coordinate read order.
template<class Ops> OriginalContextTargetPosition ReadOriginalSpatialTargetCenter(std::uint32_t owner,Ops& ops){
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  if(ops.ReadByte(owner+216u)&2u){const float x=f(owner+756u),z=f(owner+764u),y=f(owner+760u);return {x,y,z};}
  if(const auto p=ops.ReadWord(owner+388u)){
    const float x0=f(p+128u),x1=f(p+140u),y0=f(p+132u),y1=f(p+144u),z1=f(p+148u),z0=f(p+136u);
    const float half=f(0x82000a44u);return {(x1+x0)*half,(y1+y0)*half,(z1+z0)*half};
  }
  const float dx=f(owner+64u),dy=f(owner+68u),dz=f(owner+72u);
  const float x0=f(owner+128u),x1=f(owner+140u),y0=f(owner+132u),y1=f(owner+144u),z1=f(owner+148u),z0=f(owner+136u);
  const float half=f(0x82000a44u);return {(x1+x0)*half+dx,dy+(y1+y0)*half,dz+(z1+z0)*half};
}
// USA 824310D8: range compares squared 3-D center distance against a
// field of frame+8 (already squared in the source, never square again).
template<class Ops> void BuildOriginalSpatialIdleRange(std::uint32_t frame,Ops& ops){
  const auto attr=ops.ReadWord(frame+4u),owner=ops.ReadWord(frame+12u),config=ops.ReadWord(frame+8u);
  ops.WriteByte(attr+12u,0u);
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float x0=f(owner+128u),x1=f(owner+140u),z1=f(owner+148u),y0=f(owner+132u),z0=f(owner+136u),y1=f(owner+144u);
  const float half=f(0x82000a44u),x=(x0+x1)*half,y=(y1+y0)*half,z=(z1+z0)*half;
  const auto target=ReadOriginalSpatialTargetCenter(owner,ops);
  const float dy=target.y-y,dz=target.z-z,dx=target.x-x,limit=f(config+40u);
  const bool result=std::fma(dx,dx,std::fma(dz,dz,dy*dy))<limit;
  ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);
}
// USA 8244BB78, target axis helper8249EEE0. Strict angle and annulus
// gates, with the inner radius read only after the outer gate succeeds.
template<class Ops> void BuildOriginalSpatialWallPosition(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u);
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float x=f(owner+80u),z=f(owner+88u),dx=target.x-x,dz=target.z-z;
  const auto linked=ops.ReadWord(owner+388u),axis=(linked?linked:owner)+32u;
  const float ax=f(axis),az=f(axis+8u),ay=f(axis+4u),zero=f(0x820005a0u);
  float dot=std::fma(ay,zero,std::fma(az,dz,dx*ax));if(dot<zero)dot=-dot;
  bool result=false;
  if(dot<f(owner+1544u)){
    const float outer=f(owner+1364u),distance=std::fma(dz,dz,dx*dx);
    if(distance<outer*outer){const float inner=f(owner+1368u);result=distance>inner*inner;}
  }
  ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);
}
// USA 823F2428 is literally li r3,1; blr. Both registered attack
// validity wrappers invoke this same constant helper twice. No external
// callback, invented animation gate or speculative gameplay change.
template<class Ops> bool TryBuildOriginalContextSpatial(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x823f93b0u:case 0x82137090u:
    case 0x823f9410u:case 0x82170f00u:{
      (void)ops.ReadWord(frame+12u);const auto attr=ops.ReadWord(frame+4u);ops.WriteByte(attr+12u,1u);return true;
    }
    case 0x823f9710u:case 0x821367e0u:
      if constexpr(requires(U a){ops.CallSpatialWord(a,a);}){
        const auto attr=ops.ReadWord(frame+4u),owner=ops.ReadWord(frame+12u);
        ops.WriteByte(attr+12u,0u);
        if(!ops.ReadWord(owner+1216u)){
          const float value=ReadOriginalSpatialAnimation(owner,ops),threshold=std::bit_cast<float>(ops.ReadWord(0x820359a0u));
          if(value>threshold)ops.WriteByte(ops.ReadWord(frame+4u)+12u,1u);
        }
        return true;
      }else return false;
    case 0x824310d8u:case 0x82186fc0u:BuildOriginalSpatialIdleRange(frame,ops);return true;
    case 0x8244bb78u:case 0x821555e0u:BuildOriginalSpatialWallPosition(frame,ops);return true;
    default:return false;
  }
}
} // namespace hulk::eor::source_fields
