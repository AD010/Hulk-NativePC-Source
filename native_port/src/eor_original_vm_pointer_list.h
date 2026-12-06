#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826EBFB0: token, count, capacity (all 32-bit source fields).
template<class Ops> void InitializeOriginalVmPointerList(std::uint32_t list,Ops& ops){
  ops.WriteWord(list,0u);ops.WriteWord(list+8u,0u);ops.WriteWord(list+4u,0u);
}
template<class Ops> std::uint32_t ResolveOriginalVmPointerListToken(std::uint32_t token,Ops& ops){
  return token?(token&1u?token&~1u:ops.ReadWord(token)):0u;
}
// 826EC030 / identical 826E71E0. Original void function changes no
// fields if allocation fails. Count/capacity are nonnegative and count
// <= requested capacity (zero capacity argument means use count).
// The bool and size guards are native policy. Shrink/free do not delete
// pointees; caller must separately handle their lifetime.
template<class Ops> bool ResizeOriginalVmPointerList(std::uint32_t list,std::uint32_t count,std::uint32_t capacity,Ops& ops){
  if(!capacity)capacity=count;
  if(count>capacity||capacity>0x1fffffffu)return false;
  const auto old=ops.ReadWord(list);
  if(!capacity){ops.ReleaseVmPointerListStorage(old);InitializeOriginalVmPointerList(list,ops);return true;}
  if(ops.ReadWord(list+8u)!=capacity){
    const auto token=ops.AllocateVmPointerListStorage(4u*capacity);
    if(!token)return false;
    if(old){
      const auto prior=ops.ReadWord(list+4u),n=count<prior?count:prior;
      const auto src=ResolveOriginalVmPointerListToken(old,ops),dst=ResolveOriginalVmPointerListToken(token,ops);
      for(std::uint32_t i=0;i<n;++i)ops.WriteWord(dst+4u*i,ops.ReadWord(src+4u*i));
      ops.ReleaseVmPointerListStorage(old);
    }
    ops.WriteWord(list,token);ops.WriteWord(list+8u,capacity);
  }
  ops.WriteWord(list+4u,count);return true;
}
// 826EC1C8 / 826EC2D0: insert disjoint source words at an index.
// Original continues after failed growth (unsafe). Return false instead,
// preserving old state and ownership. Valid initialized list required.
template<class Ops> bool InsertOriginalVmPointerList(std::uint32_t list,std::uint32_t source,std::uint32_t index,std::uint32_t n,Ops& ops){
  const auto old=ops.ReadWord(list+4u),capacity=ops.ReadWord(list+8u);
  if(old>capacity||capacity>0x1fffffffu||index>old||n>0x1fffffffu-old||(!source&&n))return false;
  const auto count=old+n;
  if(count>capacity){
    std::uint32_t next=1u;while(next<count)next*=2u;
    if(!ResizeOriginalVmPointerList(list,count,next,ops))return false;
  }else ops.WriteWord(list+4u,count);
  const auto dst=ResolveOriginalVmPointerListToken(ops.ReadWord(list),ops);
  for(auto i=old;i>index;--i)ops.WriteWord(dst+4u*(i-1u+n),ops.ReadWord(dst+4u*(i-1u)));
  for(std::uint32_t i=0;i<n;++i)ops.WriteWord(dst+4u*(index+i),ops.ReadWord(source+4u*i));
  return true;
}
// 826EC130: ONLY for a list of polymorphic objects with deleting slot24.
// Resource descriptors are not established to be this object type.
// Synchronous non-reentrant callbacks, valid disjoint list storage.
template<class Ops> void DestroyOriginalVmPolymorphicPointerList(std::uint32_t list,Ops& ops){
  const auto base=ResolveOriginalVmPointerListToken(ops.ReadWord(list),ops),n=ops.ReadWord(list+4u);
  for(std::uint32_t i=0;i<n;++i){const auto p=ops.ReadWord(base+4u*i);if(p)ops.CallVmListDeletingDestructor(ops.ReadWord(ops.ReadWord(p)+24u),p,1u);}
  ops.ReleaseVmPointerListStorage(ops.ReadWord(list));InitializeOriginalVmPointerList(list,ops);
}
} // namespace hulk::eor::source_fields
