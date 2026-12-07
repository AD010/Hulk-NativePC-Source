#pragma once
#include "eor_original_vm_context_input_builders.h"

namespace hulk::eor::source_fields {
// USA 821E3638 / 826B0918. The original updates the shared status
// byte only on a successful tree lookup. A miss preserves the output.
template<class Ops> void ReadOriginalSprintPermission(std::uint32_t object,std::uint32_t id,std::uint32_t& out,Ops& ops){
  auto node=ops.ReadWord(object+12u);
  while(node){
    const auto key=ops.ReadWord(node+20u);
    if(key==id){
      const auto value=ops.ReadWord(node+24u);
      const bool active=ops.ReadWord(value+12u)==1u;
      ops.WriteByte(0x82e5357cu,active);
      out=active?ops.ReadByte(value):0u;
      (void)ops.ReadByte(0x82e5357cu);
      return;
    }
    node=ops.ReadWord(node+(id>key?4u:0u));
  }
}
// USA 823701B0. Each loop resolves the current config anew; count is
// signed and comes from the word preceding the ID array.
template<class Ops> bool IsOriginalSprintConfigured(std::uint32_t id,Ops& ops){
  const auto root=ops.ReadWord(0x82e525ecu);
  if(!root||!ResolveOriginalContextTable(root+180u,ops))return false;
  for(std::uint32_t i=0;;++i){
    const auto config=ResolveOriginalContextTable(ops.ReadWord(0x82e525ecu)+180u,ops);
    const auto data=ops.ReadWord(config+204u),count=data?ops.ReadWord(data-4u):0u;
    if(count>0x7fffffffu||i>=count)return false;
    const auto current=ResolveOriginalContextTable(ops.ReadWord(0x82e525ecu)+180u,ops);
    if(ops.ReadWord(ops.ReadWord(current+204u)+4u*i)==id)return true;
  }
}
// USA 821D1268. The first lookup is observable even in global mode.
// When global mode is off, the second lookup reuses the byte scratch.
template<class Ops> bool CanOriginalBruceSprint(std::uint32_t owner,std::uint32_t id,Ops& ops){
  std::uint32_t value=0u;
  ReadOriginalSprintPermission(ops.ReadWord(owner+1624u),id,value,ops);
  if(ops.ReadWord(0x82e5aa94u))value=IsOriginalSprintConfigured(id,ops);
  else ReadOriginalSprintPermission(ops.ReadWord(owner+1624u),id,value,ops);
  return value!=0u||ops.ReadByte(0x82e4dea1u)!=0u;
}
// Four original wrappers. A successful cast is required by the original;
// reject invalid casts instead of dereferencing a null source receiver.
template<class Ops> bool TryBuildOriginalContextSprint(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x82209b18u:case 0x8215acf0u:
    case 0x82209d00u:case 0x821609c0u:
    case 0x8221d210u:case 0x82142f40u:
    case 0x8221d758u:case 0x821295e0u:break;
    default:return false;
  }
  if constexpr(requires(U a){ops.CallContextMetadata(a,a);ops.CallOriginalInputClock(a,a,a);ops.CallOriginalInputWord(a,a);ops.CallOriginalInputState(a,a,a,a);}){
    const auto owner=ops.ReadWord(frame+12u);
    if(!TestOriginalContextOwnerClass(owner,0x82e4de64u,ops))return false;
    constexpr U id=0x1f789231u;
    const bool result=ops.ReadByte(owner+988u)!=0u||(CanOriginalBruceSprint(owner,id,ops)&&QueryOriginalBruceInput(owner,id,ops));
    ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);return true;
  }else return false;
}
} // namespace hulk::eor::source_fields
