#pragma once
#include "eor_original_vm_context_melee_builders.h"

namespace hulk::eor::source_fields {
// USA 8242B2C0: desired range uses the stored destination, not the
// common target resolver. Mode >=3 leaves the result untouched. Mode 0
// performs two independent original melee-radius queries.
template<class Ops> void BuildOriginalContextDesiredRange(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u);
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float tx=f(owner+1224u);const auto mode=ops.ReadWord(owner+1476u);
  const float dx=tx-f(owner+80u),tz=f(owner+1232u),dz=tz-f(owner+88u);
  if(mode>=3u)return;
  bool result;
  if(mode==0u){
    const float distance=std::fma(dz,dz,dx*dx);
    const float first=ReadOriginalContextMeleeRadius(owner,ops);
    const float second=ReadOriginalContextMeleeRadius(owner,ops);
    result=distance<first*second;
  }else{
    const float radius=f(owner+(mode==1u?1364u:1460u));
    result=std::fma(dz,dz,dx*dx)<radius*radius;
  }
  ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);
}
// USA 82459CE8 -> 82455E30: choose the larger of two radii, reload
// the second field on that path, then compute horizontal distance.
// Original caller captures the output attribute before the helper.
template<class Ops> void BuildOriginalContextPoleRange(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u);
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float base=f(owner+1372u),other=f(owner+1472u);
  const float radius=base>other?base:f(owner+1472u);
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const float z=f(owner+88u),x=f(owner+80u);
  const float dz=target.z-z,dx=target.x-x;
  ops.WriteByte(attr+12u,std::fma(dx,dx,dz*dz)<radius*radius);
}
// USA 824623C0 / 82462440. The shared time service's slot 16 returns
// binary32; its receiver and argument are original source identities.
// The actual service is an external ABI, not a synthesized timer.
template<class Ops> std::uint32_t ReadOriginalContextBackupClock(Ops& ops){
  const auto service=ops.ReadWord(0x82e71760u);
  return ops.CallContextBackupClockBits(ops.ReadWord(ops.ReadWord(service)+16u),service,0x82e67e60u);
}
template<class Ops> void BuildOriginalContextShouldCallBackup(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u);
  bool ready=false;
  if(ops.ReadByte(owner+1448u)){
    const float now=std::bit_cast<float>(ReadOriginalContextBackupClock(ops));
    const float interval=std::bit_cast<float>(ops.ReadWord(owner+1452u));
    const float last=std::bit_cast<float>(ops.ReadWord(0x82e61188u));
    ready=now-last<interval?false:true;
  }
  ops.WriteByte(attr+12u,ready);
}
// USA 82430B98: end carry, then reload the vtable before the second
// call. The second argument is a binary32 constant (200.0f).
template<class Ops> void BuildOriginalContextEndCarry(std::uint32_t frame,Ops& ops){
  const auto owner=ops.ReadWord(frame+12u);
  ops.CallContextCarryEnd(ops.ReadWord(ops.ReadWord(owner)+524u),owner);
  const auto vt=ops.ReadWord(owner);
  const auto value=ops.ReadWord(0x820139c8u);
  ops.CallContextCarryFloat(ops.ReadWord(vt+452u),owner,value);
}
// Only authenticated registered methods and resolved bodies. Required
// capabilities are checked before memory access; no implicit fallback.
// Finite binary32 inputs/intermediates, RN-even, no fast-math/contraction.
template<class Ops> bool TryBuildOriginalContextAction(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x8242b2c0u: case 0x8212ef60u:
      if constexpr(requires(U a){ops.CallContextMeleeObject(a,a);ops.CallContextMeleeRadiusBits(a,a);}){BuildOriginalContextDesiredRange(frame,ops);return true;}else return false;
    case 0x82459ce8u: case 0x82178b80u:BuildOriginalContextPoleRange(frame,ops);return true;
    case 0x82463810u: case 0x82145090u:
      if constexpr(requires(U a){ops.CallContextBackupClockBits(a,a,a);}){BuildOriginalContextShouldCallBackup(frame,ops);return true;}else return false;
    case 0x82463850u: case 0x82146110u:
      if constexpr(requires(U a){ops.CallContextBackupClockBits(a,a,a);ops.WriteWord(a,a);}){const auto owner=ops.ReadWord(frame+12u);(void)owner;ops.WriteWord(0x82e61188u,ReadOriginalContextBackupClock(ops));return true;}else return false;
    case 0x82430b98u: case 0x821267b0u:
      if constexpr(requires(U a){ops.CallContextCarryEnd(a,a);ops.CallContextCarryFloat(a,a,a);}){BuildOriginalContextEndCarry(frame,ops);return true;}else return false;
    default:return false;
  }
}
} // namespace hulk::eor::source_fields
