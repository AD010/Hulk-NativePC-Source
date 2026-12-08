#pragma once
#include "eor_original_effect_consumer.h"
#include "eor_original_effect_handle.h"

namespace hulk::eor::source_fields {
// USA 823714E8. Count and tagged backing token are captured once;
// on a hit the backing address and entry are resolved again.
template<class Ops> std::uint32_t FindOriginalEffectOwnerGroup(std::uint32_t table,std::uint32_t id,Ops& ops){
  const auto count=ops.ReadWord(table+12u);if(!count)return 0u;
  const auto token=ops.ReadWord(table+8u);
  const auto base=[&](){return token&1u?token&~1u:ops.ReadWord(token);};
  for(std::uint32_t i=0;i<count;++i){
    const auto p=ops.ReadWord(base()+4u*i);
    if(ops.ReadWord(p+4u)==id)return ops.ReadWord(base()+4u*i);
  }
  return 0u;
}
// USA 82364C90. The second ID selects a virtual8 member of the group.
template<class Ops> std::uint32_t ResolveOriginalEffectOwner(std::uint32_t manager,std::uint32_t id,std::uint32_t group,Ops& ops){
  if(id==0xffffffffu)return 0u;
  const auto p=FindOriginalEffectOwnerGroup(ops.ReadWord(manager+48u),id,ops);
  if(!p)return 0u;
  return ops.CallEffectMemberWord(ops.ReadWord(ops.ReadWord(p)+8u),p,group);
}
// USA 822E4168. Reconstitute the 51 initialized bytes, then replace
// the transmitted member word via virtual64 and conditionally resolve
// the owner using the command's IDs (+64/+68) and halfword flag (+72).
// Finite binary32 values; distinct live command and destination.
template<class Ops> void DecodeOriginalEffectStartCommand(std::uint32_t command,std::uint32_t request,Ops& ops){
  for(std::uint32_t i=0;i<48u;i+=4u)ops.WriteWord(request+i,ops.ReadWord(command+12u+i));
  for(std::uint32_t i=48u;i<51u;++i)ops.WriteByte(request+i,ops.ReadByte(command+12u+i));
  const auto service=ops.ReadWord(0x82e680c0u);
  ops.WriteWord(request+4u,ops.CallEffectDecodeWord(ops.ReadWord(ops.ReadWord(service)+64u),service));
  if(ops.ReadHalf(command+72u)&4u){
    const auto group=ops.ReadWord(command+64u),id=ops.ReadWord(command+68u),manager=ops.ReadWord(0x82e5aa94u);
    ops.WriteWord(request+32u,ResolveOriginalEffectOwner(manager,id,group,ops));
  }
}
// USA 822E4860. Caller provides exclusive writable 51-byte scratch.
// Allocation must succeed as in original; concrete effect creation
// remains the 8261E1D0 service. Even a null effect creates a record.
// Consumer list owns the 40-byte record, not the producer's handle.
template<class Ops> void ExecuteOriginalEffectStart(std::uint32_t command,std::uint32_t request,Ops& ops){
  if(!ops.ReadByte(0x82e52e6cu))return;
  const auto p=ops.AllocateVmValue(40u,40u);
  if(p)InitializeOriginalEffectHandle(p,ops);
  ops.WriteWord(request,0u);ops.WriteWord(request+4u,0u);
  ops.WriteWord(request+32u,0u);ops.WriteWord(request+36u,0u);ops.WriteByte(request+49u,0u);
  const auto zero=ops.ReadWord(0x820005a0u);ops.WriteWord(request+16u,zero);ops.WriteByte(request+50u,0u);
  ops.WriteWord(request+12u,zero);ops.WriteWord(request+8u,zero);
  for(std::uint32_t i=20u;i<32u;i+=4u)ops.WriteWord(request+i,ops.ReadWord(0x82e3109cu+i-20u));
  const auto one=ops.ReadWord(0x82000428u);ops.WriteWord(request+44u,one);ops.WriteWord(request+40u,0xffffffffu);ops.WriteByte(request+48u,1u);
  DecodeOriginalEffectStartCommand(command,request,ops);
  ops.WriteWord(p+8u,ops.ReadWord(command+4u));
  ops.SetOwnerReference(p+4u,ops.CreateOriginalEffect(request));
  for(std::uint32_t i=12u;i<24u;i+=4u)ops.WriteWord(p+i,ops.ReadWord(request+i-4u));
  for(auto i:{32u,28u,24u})ops.WriteWord(p+i,zero);
  ops.WriteWord(p+36u,one);
  PrependOriginalScriptFrame(0x82e52e78u,p,ops);
}
} // namespace hulk::eor::source_fields
