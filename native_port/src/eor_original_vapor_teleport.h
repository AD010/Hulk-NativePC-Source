#pragma once
#include "eor_original_vm_context_range_builders.h"
#include "eor_original_vm_context_vapor_teleport_particle.h"
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA private source scratch. All seven regions must be distinct, live
// and writable for the synchronous handler: 12/12/51/64/12/20/76 bytes.
struct OriginalVaporTeleportScratch {std::uint32_t direction,destination,request,matrix,endpoint,filter,hit;};
// USA 82482318, nested825F6960. Ray uses owner+80 as its first vector,
// not a copy. Callback may change owner position and hit fraction.
// Preserve mask4, both filter flags, untouched padding, exact 30.0 and
// 0.95 source constants. Returns the original binary32 fraction or 1.
template<class Ops> float QueryOriginalVaporTeleportDirection(std::uint32_t owner,OriginalVaporTeleportScratch s,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float v){ops.WriteWord(a,std::bit_cast<U>(v));};
  const float dx=f(s.direction),scale=f(0x820026b8u),dy=f(s.direction+4u),dz=f(s.direction+8u);
  w(s.direction,dx*scale);w(s.direction+4u,dy*scale);w(s.direction+8u,dz*scale);
  ops.WriteWord(s.filter,4u);ops.WriteByte(s.filter+13u,1u);ops.WriteByte(s.filter+14u,1u);
  for(U i:{16u,4u,8u})ops.WriteWord(s.filter+i,0u);
  ops.WriteByte(s.filter+12u,0u);
  const float x=f(s.direction);const auto vt=ops.ReadWord(owner+8u);
  const float y=f(s.direction+4u),z=f(s.direction+8u),zero=f(0x820005a0u);
  w(s.hit+16u,zero);w(s.hit+20u,zero);ops.WriteByte(s.filter+12u,0u);
  w(s.hit+24u,zero);ops.WriteWord(s.hit+56u,0u);w(s.hit+28u,zero);ops.WriteByte(s.hit+68u,0u);
  w(s.hit+32u,zero);ops.WriteWord(s.hit+64u,0xffffffffu);w(s.hit+36u,zero);
  const auto method=ops.ReadWord(vt+4u);
  w(s.hit+40u,zero);ops.WriteWord(s.hit+60u,0u);w(s.hit+44u,zero);ops.WriteWord(s.hit+72u,0u);
  for(U i:{48u,52u,0u,4u,8u,12u})w(s.hit+i,zero);
  w(s.endpoint,x+f(owner+80u));const float oy=f(owner+84u),oz=f(owner+88u);w(s.endpoint+4u,oy+y);w(s.endpoint+8u,oz+z);
  const auto hit=ops.CallOriginalVaporTeleportRay(method,owner+8u,s.filter,owner+80u,s.endpoint,s.hit);
  const float rx=f(s.direction),posy=f(owner+84u);
  if(hit&255u){
    const float fraction=f(s.hit+16u),ry=f(s.direction+4u),rz=f(s.direction+8u),posz=f(owner+88u),factor=f(0x82003c38u);
    const float posx=f(owner+80u);
    w(s.destination,posx+(rx*fraction)*factor);w(s.destination+4u,posy+(ry*fraction)*factor);w(s.destination+8u,posz+(rz*fraction)*factor);
    return fraction;
  }
  const float posx=f(owner+80u),ry=f(s.direction+4u),rz=f(s.direction+8u),posz=f(owner+88u);
  w(s.destination,posx+rx);const float one=f(0x82000428u);w(s.destination+4u,posy+ry);w(s.destination+8u,posz+rz);return one;
}
// USA 821B8C28. Three private float lanes; retain exact FMA order and
// zero-length branch (no invented fallback direction or normalization).
template<class Ops> OriginalContextTargetPosition NormalizeOriginalVaporVector(OriginalContextTargetPosition v,Ops& ops){
  const auto zero=std::bit_cast<float>(ops.ReadWord(0x820005a0u));
  const float length=std::sqrt(std::fma(v.z,v.z,std::fma(v.x,v.x,v.y*v.y)));
  if(length!=zero){const auto inv=std::bit_cast<float>(ops.ReadWord(0x82000428u))/length;v={v.x*inv,v.y*inv,v.z*inv};}
  return v;
}
// USA 826BF940, three nested821B8C28 calls. All local vectors are
// private and nonescaping; matrix is the original 16-word output.
// Finite binary32 inputs/intermediates, RN-even, no fast math.
template<class Ops> void BuildOriginalVaporTeleportMatrix(std::uint32_t matrix,std::uint32_t destination,std::uint32_t target,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float v){ops.WriteWord(a,std::bit_cast<U>(v));};
  const float tx=f(target),ty=f(target+4u),dx=f(destination),dy=f(destination+4u),tz=f(target+8u),dz=f(destination+8u);
  const auto forward=NormalizeOriginalVaporVector(OriginalContextTargetPosition{tx-dx,ty-dy,tz-dz},ops);
  const float uz=f(0x82e310a4u),ux=f(0x82e3109cu),uy=f(0x82e310a0u);
  const auto right=NormalizeOriginalVaporVector(OriginalContextTargetPosition{std::fma(uy,forward.z,-(uz*forward.y)),std::fma(uz,forward.x,-(ux*forward.z)),std::fma(ux,forward.y,-(uy*forward.x))},ops);
  const auto up=NormalizeOriginalVaporVector(OriginalContextTargetPosition{std::fma(forward.y,right.z,-(forward.z*right.y)),std::fma(forward.z,right.x,-(forward.x*right.z)),std::fma(forward.x,right.y,-(forward.y*right.x))},ops);
  w(matrix,right.x);w(matrix+4u,right.y);w(matrix+8u,right.z);const auto zero=f(0x820005a0u);w(matrix+12u,zero);
  w(matrix+16u,up.x);w(matrix+20u,up.y);w(matrix+24u,up.z);w(matrix+28u,zero);
  w(matrix+32u,forward.x);w(matrix+36u,forward.y);w(matrix+40u,forward.z);w(matrix+44u,zero);
  const float z=f(destination+8u),y=f(destination+4u),x=f(destination),one=f(0x82000428u);
  w(matrix+48u,x);w(matrix+60u,one);w(matrix+56u,z);w(matrix+52u,y);
}
// USA 82483560. Four candidates in exact source order: forward,
// right, negative right, negative forward. The original admits fractions
// not below the half threshold; no-hit fraction=1 is admitted.
// When all fail, preserve original transform and still create the effect.
// Actual ray, transform virtual304, effect creation and sound services
// are explicit original ABI boundaries, not synthetic game behavior.
template<class Ops> void TeleportOriginalVapor(std::uint32_t owner,OriginalVaporTeleportScratch s,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float v){ops.WriteWord(a,std::bit_cast<U>(v));};
  const float px=f(owner+80u),py=f(owner+84u),x1=f(owner+140u),x0=f(owner+128u),z1=f(owner+148u),y0=f(owner+132u),z0=f(owner+136u),y1=f(owner+144u);
  w(s.direction,f(owner+64u));const float fy=f(owner+68u),pz=f(owner+88u),half=f(0x82000a44u);
  w(s.direction+4u,fy);w(s.direction+8u,f(owner+72u));
  const float ox=(x1+x0)*half-px,oz=(z1+z0)*half-pz,oy=(y1+y0)*half-py;
  bool admitted=!(QueryOriginalVaporTeleportDirection(owner,s,ops)<half);
  if(!admitted){for(U i=0;i<12u;i+=4u)w(s.direction+i,f(owner+32u+i));admitted=!(QueryOriginalVaporTeleportDirection(owner,s,ops)<half);}
  if(!admitted){const float x=f(owner+32u),y=f(owner+36u),z=f(owner+40u);w(s.direction,-x);w(s.direction+4u,-y);w(s.direction+8u,-z);admitted=!(QueryOriginalVaporTeleportDirection(owner,s,ops)<half);}
  if(!admitted){w(s.direction,-f(owner+64u));const float y=f(owner+68u),z=f(owner+72u);w(s.direction+4u,-y);w(s.direction+8u,-z);admitted=!(QueryOriginalVaporTeleportDirection(owner,s,ops)<half);}
  for(U i=0;i<64u;i+=4u)ops.WriteWord(s.matrix+i,ops.ReadWord(owner+32u+i));
  if(admitted){
    const auto target=ReadOriginalContextTargetPosition(owner,ops);
    w(s.direction,target.x);w(s.direction+4u,target.y);w(s.direction+8u,target.z);
    ops.WriteWord(s.direction+4u,ops.ReadWord(s.destination+4u));
    BuildOriginalVaporTeleportMatrix(s.matrix,s.destination,s.direction,ops);
    ops.CallOriginalVaporTeleportTransform(ops.ReadWord(ops.ReadWord(owner)+304u),owner,s.matrix);
    for(U i=0;i<12u;i+=4u)ops.WriteWord(owner+1376u+i,ops.ReadWord(0x82e67ee0u+i));
  }
  const auto id=ops.ReadWord(owner+1616u),q=s.request;
  for(U i:{4u,32u,36u})ops.WriteWord(q+i,0u);
  ops.WriteByte(q+48u,1u);ops.WriteWord(q,id);ops.WriteByte(q+49u,0u);ops.WriteByte(q+50u,0u);
  const auto zero=ops.ReadWord(0x820005a0u);for(U i:{16u,12u,8u})ops.WriteWord(q+i,zero);
  ops.WriteWord(q+20u,ops.ReadWord(0x82e3109cu));ops.WriteWord(q+40u,0xffffffffu);
  ops.WriteWord(q+24u,ops.ReadWord(0x82e310a0u));ops.WriteWord(q+28u,ops.ReadWord(0x82e310a4u));ops.WriteWord(q+44u,ops.ReadWord(0x82000428u));
  const auto member=(ops.ReadWord(owner+16u)&0x40000000u)?0u:ops.ReadWord(owner+96u);
  const float mx=f(s.matrix+48u);ops.WriteWord(q+4u,member);const float my=f(s.matrix+52u),mz=f(s.matrix+56u);
  w(q+8u,mx+ox);w(q+12u,my+oy);w(q+16u,mz+oz);ops.WriteByte(q+48u,1u);
  (void)ops.CreateOriginalEffect(q);PlayOriginalVaporTeleportSound(owner,ops.ReadWord(owner+1636u),ops);
}
// USA registration pair8214E240/824855E8 ->82119150/82483560.
template<class Ops> bool TryBuildOriginalContextVaporTeleport(std::uint32_t method,std::uint32_t frame,OriginalVaporTeleportScratch s,Ops& ops){
  if(method!=0x8214e240u&&method!=0x824855e8u)return false;
  TeleportOriginalVapor(ops.ReadWord(frame+12u),s,ops);return true;
}
template<class Ops> bool TryBuildOriginalContextVaporTeleport(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x8214e240u&&method!=0x824855e8u)return false;
  if constexpr(requires(U a,OriginalVaporTeleportScratch s){
    {ops.AcquireOriginalVaporTeleportScratch()} -> std::same_as<std::optional<OriginalVaporTeleportScratch>>;
    ops.ReleaseOriginalVaporTeleportScratch(s);ops.ReadWord(a);ops.ReadByte(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    {ops.CallOriginalVaporTeleportRay(a,a,a,a,a,a)} -> std::convertible_to<U>;
    ops.CallOriginalVaporTeleportTransform(a,a,a);{ops.CreateOriginalEffect(a)} -> std::convertible_to<U>;
    {ops.FindOriginalTeleportSound(a,a)} -> std::convertible_to<U>;ops.PlayOriginalTeleportSound(a,a,a);ops.CommitOriginalTeleportSound(a);
  }){
    const auto s=ops.AcquireOriginalVaporTeleportScratch();if(!s)return false;
    const auto ok=TryBuildOriginalContextVaporTeleport(method,frame,*s,ops);ops.ReleaseOriginalVaporTeleportScratch(*s);return ok;
  }else return false;
}
} // namespace hulk::eor::source_fields
