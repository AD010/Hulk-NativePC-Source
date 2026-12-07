#pragma once
#include "eor_original_vm_context_lookup.h"

namespace hulk::eor::source_fields {
// USA 8249F2A8 via 8218ADF0. Repeat the slot92 probe with a freshly
// loaded owner+388. The second successful receiver must remain live.
// Return the complete original r3; wrappers store its low byte.
template<class Ops> std::uint32_t QueryOriginalContextPlayerOnWall(std::uint32_t owner,Ops& ops){
  const auto p=ops.ReadWord(owner+388u);if(!p)return 0u;
  if(!ops.CallContextWallWord(ops.ReadWord(ops.ReadWord(p)+92u),p))return 0u;
  const auto q=ops.ReadWord(owner+388u);
  const auto r=ops.CallContextWallWord(ops.ReadWord(ops.ReadWord(q)+92u),q);
  return ops.CallContextWallWord(ops.ReadWord(ops.ReadWord(r)+4u),r);
}
// Twelve original wall-state records. Two cast-dependent variants leave
// the result untouched on cast failure. Heli clears the original byte
// before probing and reloads the result pointer afterwards.
template<class Ops> bool TryBuildOriginalContextWall(std::uint32_t method,std::uint32_t frame,Ops& ops){
  const bool cast=method==0x823d3be8u||method==0x8214a340u||method==0x823e8e90u||method==0x821199c0u;
  const bool heli=method==0x82441b10u||method==0x8216ad90u;
  if(cast){
    if constexpr(requires(std::uint32_t a){ops.CallContextMetadata(a,a);}){
      const auto owner=ops.ReadWord(frame+12u);
      if(TestOriginalContextOwnerClass(owner,0x82e62ec0u,ops)){
        ops.WriteByte(ops.ReadWord(frame+4u)+12u,0u);
        const auto result=QueryOriginalContextPlayerOnWall(owner,ops);
        ops.WriteByte(ops.ReadWord(frame+4u)+12u,result&255u);
      }
      return true;
    }else return false;
  }
  if(heli){
    const auto attr=ops.ReadWord(frame+4u),owner=ops.ReadWord(frame+12u);
    ops.WriteByte(attr+12u,0u);
    const auto result=QueryOriginalContextPlayerOnWall(owner,ops);
    ops.WriteByte(ops.ReadWord(frame+4u)+12u,result&255u);return true;
  }
  switch(method){
    case 0x82415268u:case 0x8213d480u:
    case 0x8242b390u:case 0x8213d7b0u:
    case 0x82430ae0u:case 0x82155560u:
    case 0x8244b158u:case 0x82177770u:
    case 0x8245ec60u:case 0x8217b830u:
    case 0x8246f7f0u:case 0x8217e570u:
    case 0x82485530u:case 0x8218dbf0u:
    case 0x8248e8c0u:case 0x82135d30u:
    case 0x8249ac40u:case 0x82141140u:break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u);
  ops.WriteByte(attr+12u,QueryOriginalContextPlayerOnWall(owner,ops)&255u);return true;
}
// Four pickup-target/destination records. The original slot524 takes
// the receiver and a null target, whereas slot448 takes target and 1.
// These callbacks are explicit original virtual ABI boundaries.
template<class Ops> bool TryBuildOriginalContextPickup(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  U offset;bool destination;
  switch(method){
    case 0x82431620u:case 0x82124360u:offset=1560u;destination=false;break;
    case 0x82431658u:case 0x82155350u:offset=1560u;destination=true;break;
    case 0x8244b9e8u:case 0x8212ed50u:offset=1580u;destination=false;break;
    case 0x8244ba20u:case 0x8212cf90u:offset=1580u;destination=true;break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u);
  if(destination){
    const auto vt=ops.ReadWord(owner),target=ops.ReadWord(owner+offset+4u);
    ops.CallContextPickupSelect(ops.ReadWord(vt+448u),owner,target,1u);
  }else{
    const auto target=ops.ReadWord(owner+offset),vt=ops.ReadWord(owner);
    if(target)ops.CallContextPickupSelect(ops.ReadWord(vt+448u),owner,target,1u);
    else{
      const auto method_address=ops.ReadWord(vt+524u);
      ops.WriteByte(owner+offset-4u,1u);
      ops.CallContextPickupMissing(method_address,owner,target);
    }
  }
  return true;
}
template<class Ops> bool TryBuildOriginalContextWallPickup(std::uint32_t method,std::uint32_t frame,Ops& ops){
  if constexpr(requires(std::uint32_t a){ops.CallContextWallWord(a,a);}){
    if(TryBuildOriginalContextWall(method,frame,ops))return true;
  }
  if constexpr(requires(std::uint32_t a){ops.CallContextPickupSelect(a,a,a,a);ops.CallContextPickupMissing(a,a,a);}){
    if(TryBuildOriginalContextPickup(method,frame,ops))return true;
  }
  return false;
}
} // namespace hulk::eor::source_fields
