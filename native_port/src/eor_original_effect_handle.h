#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 822E0B90, 822E0B68, 82495268. The +8 identity is NOT initialized
// by the empty constructor. Callers provide readable source-width scratch;
// copying an empty result preserves the actual scratch word at +8.
// Set/ResetOwnerReference are 826B39B8/826B3960 (OriginalOwnerRegistry).
template<class Ops> void InitializeOriginalEffectHandle(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x820173bcu);ops.WriteWord(p+4u,0u);ops.SetOwnerReference(p+4u,0u);
}
template<class Ops> void DestroyOriginalEffectHandle(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x820173bcu);ops.ResetOwnerReference(p+4u);
}
template<class Ops> void CopyConstructOriginalEffectHandle(std::uint32_t dest,std::uint32_t src,Ops& ops){
  ops.WriteWord(dest,0x820173bcu);ops.WriteWord(dest+4u,0u);
  ops.SetOwnerReference(dest+4u,ops.ReadWord(src+4u));ops.WriteWord(dest+8u,ops.ReadWord(src+8u));
}
template<class Ops> void AssignOriginalEffectHandle(std::uint32_t dest,std::uint32_t src,Ops& ops){
  ops.SetOwnerReference(dest+4u,ops.ReadWord(src+4u));ops.WriteWord(dest+8u,ops.ReadWord(src+8u));
}
// USA 822E1340. These two services represent the exact 8261E1D0
// effect construction and 822E12A0 attachment/scheduler contracts, not
// the complete 8249F098 helper. An unsuccessful create clears the slot;
// a zero request ID does not touch an existing reference.
template<class Ops> void StartOriginalEffectRequest(std::uint32_t handle,std::uint32_t request,Ops& ops){
  if(!ops.ReadWord(request))return;
  ops.SetOwnerReference(handle+4u,ops.CreateOriginalEffect(request));
  if(ops.ReadWord(handle+4u))ops.AttachOriginalEffect(handle,request);
}
// USA 8249F098. Caller supplies disjoint writable 12-byte destination,
// 12-byte temporary, 51-byte request. All must remain live through
// synchronous services. Request +51 and temp +8 on empty are untouched.
// No synthetic effect ID, host pointer conversion or broad memset.
template<class Ops> void CreateOriginalEffectHandle(std::uint32_t dest,std::uint32_t owner,
    std::uint32_t id,std::uint32_t attachment,std::uint32_t flags,std::uint32_t temp,std::uint32_t request,Ops& ops){
  InitializeOriginalEffectHandle(temp,ops);
  if(id){
    ops.WriteWord(request,id);
    const auto zero=ops.ReadWord(0x820005a0u);
    ops.WriteWord(request+16u,zero);ops.WriteWord(request+4u,0u);
    ops.WriteWord(request+12u,zero);ops.WriteWord(request+8u,zero);
    ops.WriteWord(request+32u,0u);ops.WriteWord(request+36u,0u);ops.WriteWord(request+40u,0xffffffffu);
    ops.WriteByte(request+48u,1u);
    const auto x=ops.ReadWord(0x82e3109cu);ops.WriteByte(request+49u,0u);ops.WriteWord(request+20u,x);
    ops.WriteByte(request+50u,0u);ops.WriteWord(request+24u,ops.ReadWord(0x82e310a0u));
    ops.WriteWord(request+28u,ops.ReadWord(0x82e310a4u));ops.WriteWord(request+44u,ops.ReadWord(0x82000428u));
    const auto member=(ops.ReadWord(owner+16u)&0x40000000u)?0u:ops.ReadWord(owner+96u);
    ops.WriteWord(request+4u,member);ops.WriteByte(request+48u,flags&255u);
    ops.WriteWord(request+32u,owner);ops.WriteWord(request+36u,attachment);
    ops.WriteByte(request+50u,0u);ops.WriteByte(request+49u,1u);
    StartOriginalEffectRequest(temp,request,ops);
  }
  CopyConstructOriginalEffectHandle(dest,temp,ops);DestroyOriginalEffectHandle(temp,ops);
}
} // namespace hulk::eor::source_fields
