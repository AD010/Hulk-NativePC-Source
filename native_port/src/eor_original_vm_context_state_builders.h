#pragma once
#include "eor_original_vm_context_lookup.h"
#include <bit>

namespace hulk::eor::source_fields {
// Six original state predicates. A resolved table must be live. Preserve
// repeated reference resolution even when the first predicate is false.
// Only finite binary32 comparison semantics are validated.
template<class Ops> bool TryBuildOriginalContextConfigState(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  U kind;
  switch(method){
    case 0x823d3e08u:case 0x82164d60u:kind=0;break;
    case 0x823e9008u:case 0x8212f930u:kind=1;break;
    case 0x8246f9a0u:case 0x8215ca10u:kind=2;break;
    case 0x8242b528u:case 0x82118cc0u:kind=3;break;
    case 0x8246f950u:case 0x82144430u:kind=4;break;
    case 0x8246f858u:case 0x82187080u:kind=5;break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u);
  const auto greater=[&](U ref,U lhs,U rhs){
    const auto table=ResolveOriginalContextTable(owner+ref,ops);
    const auto a=std::bit_cast<float>(ops.ReadWord(owner+lhs));
    const auto b=std::bit_cast<float>(ops.ReadWord(table+rhs));return a>b;
  };
  bool result;
  switch(kind){
    case 0:result=greater(1380u,1408u,32u);break; // 823CE308
    case 1:{const bool a=greater(1376u,1404u,40u);const bool b=greater(1376u,1516u,44u);result=a&&b;break;} // 823E55F0
    case 2:{const bool a=greater(1440u,1516u,116u);const bool b=greater(1440u,1524u,96u);result=a||b;break;} // 8246CC98
    case 3:{const auto a=ops.ReadWord(owner+1444u),b=ops.ReadWord(owner+1448u);result=(a^0x80000000u)>=(b^0x80000000u);break;} // 82423238
    case 4:result=ops.ReadWord(ResolveOriginalContextTable(owner+1440u,ops)+100u)!=0u&&greater(1440u,1528u,104u);break; // 8246CE38
    default:result=ops.ReadWord(ResolveOriginalContextTable(owner+1440u,ops)+100u)!=0u;break; // 8246CE00
  }
  ops.WriteByte(attr+12u,result);return true;
}
// Eight GetHitPoints and four direct GetRagePoints wrappers. The receiver
// is the embedded object at owner+912, not the outer owner. The return
// word is not clamped. CallContextStatWord is the original virtual ABI.
template<class Ops> bool TryBuildOriginalContextDirectStat(std::uint32_t method,std::uint32_t frame,Ops& ops){
  std::uint32_t slot;
  switch(method){
    case 0x82209a50u:case 0x821831b0u:case 0x82209d90u:case 0x82130e50u:
    case 0x8220a630u:case 0x8218d080u:case 0x8221d840u:case 0x8211ced0u:
    case 0x8221d910u:case 0x821655f0u:case 0x8221da90u:case 0x82115ef0u:
    case 0x8221db38u:case 0x8216a430u:case 0x8221de10u:case 0x821314d0u:slot=16u;break;
    case 0x8220a260u:case 0x8218bab0u:case 0x8221d710u:case 0x8215b210u:
    case 0x8221d888u:case 0x8215ae60u:case 0x8221dd10u:case 0x82166ae0u:slot=24u;break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u),p=owner+912u;
  const auto value=ops.CallContextStatWord(ops.ReadWord(ops.ReadWord(p)+slot),p);
  ops.WriteWord(attr+12u,value);return true;
}
// USA 826B9708 and 826B9640: checked identity cast and exact class test.
// The original metadata virtual call remains an explicit boundary.
template<class Ops> std::uint32_t CastOriginalContextOwner(std::uint32_t owner,std::uint32_t expected,Ops& ops){
  return TestOriginalContextOwnerClass(owner,expected,ops)?owner:0u;
}
template<class Ops> bool IsOriginalContextExactClass(std::uint32_t owner,std::uint32_t expected,Ops& ops){
  return owner&&ops.CallContextMetadata(ops.ReadWord(ops.ReadWord(owner)+8u),owner)==expected;
}
// The two rage variants require a successful original cast; the PPC
// bodies dereference its result without a null check. Do not add a fake
// zero result for invalid objects. Attribute capture timing differs.
template<class Ops> bool TryBuildOriginalContextCastStat(std::uint32_t method,std::uint32_t frame,Ops& ops){
  const bool walk=method==0x8221d1a0u||method==0x82189870u;
  if(!walk&&method!=0x8221d2a0u&&method!=0x82158580u)return false;
  const auto owner=CastOriginalContextOwner(ops.ReadWord(frame+12u),0x82e4de64u,ops);
  std::uint32_t attr=0,value;
  if(walk)attr=ops.ReadWord(frame+4u);
  const auto special=ops.ReadByte(owner+988u);
  if(!walk&&special)value=100u;
  else{const auto p=owner+912u;value=ops.CallContextStatWord(ops.ReadWord(ops.ReadWord(p)+(special?28u:24u)),p);}
  if(!walk)attr=ops.ReadWord(frame+4u);
  ops.WriteWord(attr+12u,value);return true;
}
// USA 82452C00: exact class equality (not inheritance) before +1760.
// Result attribute is reloaded after the metadata call.
template<class Ops> bool TryBuildOriginalContextHasBlonsky(std::uint32_t method,std::uint32_t frame,Ops& ops){
  if(method!=0x82452c00u&&method!=0x8216fba0u)return false;
  const auto owner=ops.ReadWord(frame+12u);
  const bool result=IsOriginalContextExactClass(owner,0x82e5f1ccu,ops)&&ops.ReadWord(owner+1760u)!=0u;
  const auto attr=ops.ReadWord(frame+4u);ops.WriteByte(attr+12u,result);return true;
}
// Three MeleeSlotAvailable records share the repeated virtual probes
// of 824B3830. The Dogpiler receiver must be nonnull, other two wrappers
// accept null. MutatedSoldier has an additional early byte rejection.
// Virtual slot32 receives owner+12 as a word argument, returns raw r3.
template<class Ops> bool TryBuildOriginalContextMeleeSlot(std::uint32_t method,std::uint32_t frame,Ops& ops){
  const bool dog=method==0x824013e8u||method==0x821732c0u;
  const bool mutant=method==0x8245eb88u||method==0x8216c240u;
  if(!dog&&!mutant&&method!=0x8244b0a0u&&method!=0x8216d690u)return false;
  const auto owner=ops.ReadWord(frame+12u);
  std::uint32_t attr=0,result=1u;
  if(dog)attr=ops.ReadWord(frame+4u);
  const auto target=[&](){return ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(owner)+408u),owner);};
  const auto linked=[&](std::uint32_t p){return ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(p)+96u),p);};
  if(mutant&&owner&&ops.ReadByte(owner+1468u))result=0u;
  else if((dog||owner)&&target()&&linked(target())){
    const auto p=linked(target());const auto vt=ops.ReadWord(p),arg=ops.ReadWord(owner+12u);
    result=ops.CallContextMeleeSlot(ops.ReadWord(vt+32u),p,arg);
  }
  if(!dog)attr=ops.ReadWord(frame+4u);
  ops.WriteByte(attr+12u,result&255u);return true;
}
// Each optional ABI is checked independently, so older backends retain
// their existing capabilities. Unknown/unsupported methods do not access memory.
template<class Ops> bool TryBuildOriginalContextState(std::uint32_t method,std::uint32_t frame,Ops& ops){
  if(TryBuildOriginalContextConfigState(method,frame,ops))return true;
  if constexpr(requires(std::uint32_t a){ops.CallContextStatWord(a,a);}){
    if(TryBuildOriginalContextDirectStat(method,frame,ops))return true;
    if constexpr(requires(std::uint32_t a){ops.CallContextMetadata(a,a);}){
      if(TryBuildOriginalContextCastStat(method,frame,ops))return true;
    }
  }
  if constexpr(requires(std::uint32_t a){ops.CallContextMetadata(a,a);}){
    if(TryBuildOriginalContextHasBlonsky(method,frame,ops))return true;
  }
  if constexpr(requires(std::uint32_t a){ops.CallContextAttackWord(a,a);ops.CallContextMeleeSlot(a,a,a);}){
    if(TryBuildOriginalContextMeleeSlot(method,frame,ops))return true;
  }
  return false;
}
} // namespace hulk::eor::source_fields
