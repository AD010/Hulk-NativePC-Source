#pragma once
#include "eor_original_vm_context_range_builders.h"

namespace hulk::eor::source_fields {
// USA catalog bodies below. Valid live source objects; finite binary32
// inputs and intermediates, RN-even, no fast-math or implicit contraction.
// Distances are horizontal unless an explicit height test is performed.
// Preserve independent virtual radius queries, including vtable reload.
template<class Ops> bool TryBuildOriginalContextDistance(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  U offset=0u,mode=0u;
  switch(method){
    case 0x824635f8u: case 0x821416f0u:offset=1360u;break;
    case 0x82463678u: case 0x82172a30u:
    case 0x8245eab8u: case 0x82186b30u:offset=1364u;break;
    case 0x824636f8u: case 0x82126440u:offset=1368u;break;
    case 0x82463778u: case 0x82189dd0u:
    case 0x82459ae0u: case 0x8212eab0u:
    case 0x82459c68u: case 0x8215a580u:
    case 0x82459d20u: case 0x8218b410u:offset=1372u;break;
    case 0x82459b60u: case 0x8217eec0u:offset=1380u;break;
    case 0x82431428u: case 0x82126da0u:mode=1u;break;
    case 0x8244b878u: case 0x8217c750u:mode=2u;break;
    case 0x82485470u: case 0x8211c2e0u:
    case 0x8248e800u: case 0x82150b10u:
    case 0x8249ab80u: case 0x8217b210u:
      if constexpr(requires(U a){ops.CallContextDistanceRadiusBits(a,a);})mode=3u;
      else return false;
      break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u);
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  bool result=false;
  if(mode==0u){
    const float dx=target.x-f(owner+80u),dz=target.z-f(owner+88u);
    const float radius=f(owner+offset);
    result=std::fma(dz,dz,dx*dx)<radius*radius;
  }else if(mode==3u){
    if constexpr(requires(U a){ops.CallContextDistanceRadiusBits(a,a);}){
      const float z=f(owner+88u);const auto vt=ops.ReadWord(owner);const float x=f(owner+80u);
      const float dz=target.z-z,dx=target.x-x;
      const float squared=std::fma(dx,dx,dz*dz);
      const float first=std::bit_cast<float>(ops.CallContextDistanceRadiusBits(ops.ReadWord(vt+572u),owner));
      const float second=std::bit_cast<float>(ops.CallContextDistanceRadiusBits(ops.ReadWord(ops.ReadWord(owner)+572u),owner));
      result=squared<first*second;
    }
  }else{
    float dy=target.y-f(owner+84u);
    const float dx=target.x-f(owner+80u),z=f(owner+88u);
    const float zero=f(0x820005a0u),dz=target.z-z;
    if(dy<zero)dy=-dy;
    if(mode==1u){
      if(dy>f(0x82004500u))result=true;
      else{const float radius=f(owner+1384u);result=std::fma(dz,dz,dx*dx)>radius*radius;}
    }else if(dy>f(0x82000ce8u))result=true;
    else{
      const float radius=f(owner+1364u),factor=f(0x820024f4u);
      result=std::fma(dz,dz,dx*dx)>(radius*radius)*factor;
    }
  }
  const auto attr=ops.ReadWord(frame+4u);ops.WriteByte(attr+12u,result);return true;
}
} // namespace hulk::eor::source_fields
