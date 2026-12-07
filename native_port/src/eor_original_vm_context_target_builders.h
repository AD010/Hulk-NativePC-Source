#pragma once
#include "eor_original_vm_context_lookup.h"
#include <bit>

namespace hulk::eor::source_fields {
// Eleven registered predicates. The seven target queries require a
// successful original cast and live receivers on repeated probes.
// Failed casts in the two soldier predicates leave the result unchanged.
template<class Ops> bool TryBuildOriginalContextTarget(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method==0x823f9368u||method==0x82129080u){
    const auto attr=ops.ReadWord(frame+4u),owner=ops.ReadWord(frame+12u);
    ops.WriteByte(attr+12u,0u);
    const float a=std::bit_cast<float>(ops.ReadWord(owner+1520u));
    const float b=std::bit_cast<float>(ops.ReadWord(0x820005a0u));
    bool result=true;
    if(!(a<b)){const auto count=ops.ReadWord(owner+1216u);result=count==0u||count>0x7fffffffu;}
    // The original signed-positive life count rejects falling;
    // nonpositive count permits it. Do not normalize the count to bool.
    ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);return true;
  }
  if constexpr(requires(U a){ops.CallContextMetadata(a,a);}){
    if(method==0x8221d7e8u||method==0x8212f830u){
      const auto owner=ops.ReadWord(frame+12u);
      const bool valid=TestOriginalContextOwnerClass(owner,0x82e4de64u,ops);
      const auto attr=ops.ReadWord(frame+4u);
      ops.WriteByte(attr+12u,valid?ops.ReadByte(owner+991u):0u);return true;
    }
    if(method==0x823d3b88u||method==0x82121db0u||method==0x823e8e30u||method==0x82175d70u){
      const auto owner=ops.ReadWord(frame+12u);
      if(TestOriginalContextOwnerClass(owner,0x82e62ec0u,ops)){
        ops.WriteByte(ops.ReadWord(frame+4u)+12u,0u);
        const auto value=ops.ReadWord(owner+1216u);
        ops.WriteByte(ops.ReadWord(frame+4u)+12u,value==0u);
      }
      return true;
    }
    if constexpr(requires(U a){ops.CallContextAttackWord(a,a);}){
      U link_slot,result_slot;
      switch(method){
        case 0x823d3c58u:case 0x8211fc00u:
        case 0x823e8ee8u:case 0x8218be40u:
        case 0x824152b8u:case 0x82148de0u:
        case 0x8246f890u:case 0x82131450u:link_slot=96u;result_slot=4u;break;
        case 0x823d3d18u:case 0x8216b1e0u:
        case 0x823e9058u:case 0x821611c0u:
        case 0x8246f9d8u:case 0x8213c090u:link_slot=92u;result_slot=56u;break;
        default:return false;
      }
      const auto candidate=ops.ReadWord(frame+12u);
      const auto owner=TestOriginalContextOwnerClass(candidate,0x82e62ec0u,ops)?candidate:0u;
      ops.WriteByte(ops.ReadWord(frame+4u)+12u,0u);
      const auto call=[&](U p,U slot){return ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(p)+slot),p);};
      U result=0u;
      if(call(owner,408u)&&call(call(owner,408u),link_slot))result=call(call(call(owner,408u),link_slot),result_slot);
      ops.WriteByte(ops.ReadWord(frame+4u)+12u,result&255u);return true;
    }
  }
  return false;
}
} // namespace hulk::eor::source_fields
