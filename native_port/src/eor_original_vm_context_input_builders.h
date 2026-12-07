#pragma once
#include "eor_original_vm_context_lookup.h"
#include <bit>
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825AECD8: unlike 825AE888, the descriptor is at +4 and
// the offset at +0. Both addresses are original source-width fields.
template<class Ops> std::uint32_t ResolveOriginalInputConfiguration(std::uint32_t ref,Ops& ops){
  const auto desc=ops.ReadWord(ref+4u);if(!desc)return 0u;
  const auto token=ops.ReadWord(desc+28u);
  const auto base=(token&1u)?token&~1u:ops.ReadWord(token);
  return ops.ReadWord(ref)+base;
}
// USA 8260B888. Unsigned slot check, no invented controller fallback.
template<class Ops> std::uint32_t ReadOriginalInputDevice(std::uint32_t service,std::uint32_t slot,Ops& ops){
  return slot<16u?ops.ReadWord(service+164u+92u*slot):0u;
}
// USA 8260B1A0. Device-specific binding list, virtual12 returns the
// binding type. Keep the original low-bit filter even for unusual types.
template<class Ops> std::uint32_t FindOriginalInputBinding(std::uint32_t entry,std::uint32_t type,Ops& ops){
  if(!entry)return 0u;
  const auto table=ops.ReadWord(entry);
  if((ops.ReadWord(table+8u)==0u?1u:0u)&type)return 0u;
  for(auto node=ops.ReadWord(table);node;node=ops.ReadWord(node+8u)){
    const auto binding=ops.ReadWord(node);
    if(ops.CallOriginalInputWord(ops.ReadWord(ops.ReadWord(binding)+12u),binding)==type)return binding;
  }
  return 0u;
}
// USA 8260B218. A nonzero virtual16 result ends traversal, even if the
// command mask subsequently rejects it. Device and its table must live.
template<class Ops> std::uint32_t QueryOriginalInputDevice(std::uint32_t device,std::uint32_t type,std::uint32_t code,Ops& ops){
  const auto table=ops.ReadWord(device);
  if(ops.ReadWord(table+80u)!=device||!(type&0x10000000u))return 0u;
  for(auto entry=ops.ReadWord(table+88u);entry;entry=ops.ReadWord(entry+8u)){
    const auto binding=FindOriginalInputBinding(entry,type,ops);
    if(binding){
      const auto result=ops.CallOriginalInputState(ops.ReadWord(ops.ReadWord(binding)+16u),binding,code,0u);
      if(result)return result;
    }
  }
  return 0u;
}
// USA 8229C950. Original input requires an existing command record and
// a valid device for nonempty mappings. Missing command is rejected
// before accessing address 20, an explicit host safety extension.
// Returns the boolean original for all valid source records.
template<class Ops> bool QueryOriginalInputCommand(std::uint32_t object,std::uint32_t id,Ops& ops){
  using U=std::uint32_t;
  const auto config=ResolveOriginalInputConfiguration(object+272u,ops);
  if(!config)return false;
  const auto data=ops.ReadWord(config+92u),count=data?ops.ReadWord(data-4u):0u;
  U record=0u;
  if(count<=0x7fffffffu)for(U i=0;i<count;++i){const auto p=data+24u*i;if(ops.ReadWord(p+4u)==id){record=p;break;}}
  if(!record)return false;
  const bool any=ops.ReadWord(record+20u)!=0u;
  const auto mappings=ops.ReadWord(record+16u),n=mappings?ops.ReadWord(mappings-4u):0u;
  if(!n||n>0x7fffffffu)return false;
  const auto slot=ops.ReadWord(0x82e522f8u),service=ops.ReadWord(0x82e72678u);
  const auto device=ReadOriginalInputDevice(service,slot,ops);if(!device)return false;
  U matches=0u;
  for(U i=0;i<n;++i){
    const auto entry=ops.ReadWord(record+16u)+16u*i;
    const auto info=ResolveOriginalContextTable(entry+4u,ops);
    if(!info)return false;
    const auto mode=ops.ReadWord(info+12u);
    U type=0u,code=0u;
    if(mode<3u){type=mode==0u?0x50000008u:mode==1u?0x10000020u:0x10000010u;code=ops.ReadWord(info+20u);}
    const auto mask=ops.ReadWord(entry+12u);
    if(QueryOriginalInputDevice(device,type,code,ops)&mask)++matches;
  }
  return any?matches!=0u:matches==n;
}
// USA 821CCFB0 and nested821C9B00. Clock service ABI differs from the
// Police backup clock: second argument is owner+960, not a global ID.
template<class Ops> bool QueryOriginalBruceInput(std::uint32_t owner,std::uint32_t id,Ops& ops){
  const auto service=ops.ReadWord(0x82e71760u);
  const float value=std::bit_cast<float>(ops.CallOriginalInputClock(ops.ReadWord(ops.ReadWord(service)+16u),service,owner+960u));
  const float threshold=std::bit_cast<float>(ops.ReadWord(0x82001db0u));
  if(!(value>threshold)||ops.ReadByte(owner+920u))return false;
  return QueryOriginalInputCommand(ops.ReadWord(owner+948u),id,ops);
}
// Eight authenticated record/thunk pairs. Cast-dependent records retain
// the original successful-cast contract. Failed casts are rejected as a
// host safety extension, before invoking input with a null receiver.
template<class Ops> bool TryBuildOriginalContextInput(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  U mode=0u;
  switch(method){
    case 0x821fbad0u:case 0x8213b0d0u:
    case 0x8221d160u:case 0x8215dc60u:
    case 0x8221d310u:case 0x82167ff0u:
    case 0x8221d8d0u:case 0x82154c60u:
    case 0x8221dc00u:case 0x8214e130u:break;
    case 0x82209cb0u:case 0x82162280u:mode=1u;break;
    case 0x8221e0f0u:case 0x82120c40u:mode=2u;break;
    case 0x8221e170u:case 0x82154e60u:mode=3u;break;
    default:return false;
  }
  if constexpr(requires(U a){ops.CallOriginalInputClock(a,a,a);ops.CallOriginalInputWord(a,a);ops.CallOriginalInputState(a,a,a,a);}){
    if(mode==1u||mode==2u){
      if constexpr(requires(U a){ops.CallContextMetadata(a,a);}){
        const auto owner=ops.ReadWord(frame+12u);
        if(!TestOriginalContextOwnerClass(owner,0x82e4de64u,ops))return false;
        const auto attr=ops.ReadWord(frame+4u);
        if(mode==1u){ops.WriteByte(attr+12u,QueryOriginalBruceInput(owner,0x10cff07bu,ops));return true;}
        ops.WriteByte(attr+12u,0u);
        if(QueryOriginalBruceInput(owner,0x84055d8au,ops)&&ops.ReadByte(owner+989u))ops.WriteByte(ops.ReadWord(frame+4u)+12u,1u);
        return true;
      }else return false;
    }
    if(mode==3u){
      const auto attr=ops.ReadWord(frame+4u),owner=ops.ReadWord(frame+12u);
      ops.WriteByte(attr+12u,0u);
      if(QueryOriginalBruceInput(owner,0x514cb953u,ops))ops.WriteByte(ops.ReadWord(frame+4u)+12u,1u);
    }else{
      const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u);
      ops.WriteByte(attr+12u,QueryOriginalBruceInput(owner,0x10cff07bu,ops));
    }
    return true;
  }else return false;
}
} // namespace hulk::eor::source_fields
