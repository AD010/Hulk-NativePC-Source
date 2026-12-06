#pragma once
#include "eor_original_vm_resource_descriptor.h"
#include "eor_original_vm_resource_path.h"
#include "eor_original_vm_pointer_list.h"

namespace hulk::eor::source_fields {
// USA 826EC3F8..826EC5DC: quoted path or case-insensitive nothing,
// followed by the exact identifier AS and a category identifier <100 bytes.
// Only positive signed bytes <=32 are whitespace. A trailing token is
// left for the caller. No allocation or publication in this scanner.
struct OriginalVmResourceExpression {
  std::uint32_t path=0,path_length=0,category=0,category_length=0,end=0;
};
template<class Ops> bool ScanOriginalVmResourceExpression(std::uint32_t text,OriginalVmResourceExpression& result,Ops& ops){
  const auto skip=[&](std::uint32_t p){while(ops.ReadByte(p)>0u&&ops.ReadByte(p)<=32u)++p;return p;};
  const auto fold=[](std::uint32_t c){return c>=65u&&c<=90u?c+32u:c;};
  auto p=skip(text);OriginalVmResourceExpression r{};
  r.path=p+1u;
  if(ops.ReadByte(p)==39u){
    ++p;while(ops.ReadByte(p)&&ops.ReadByte(p)!=39u)++p;
    if(ops.ReadByte(p)!=39u)return false;
    r.path_length=p-r.path;++p;
  }else{
    if(OriginalVmIdentifierLength(p,ops)!=7u)return false;
    constexpr char nothing[]="nothing";
    for(std::uint32_t i=0;i<7u;++i)if(fold(ops.ReadByte(p+i))!=static_cast<std::uint32_t>(nothing[i]))return false;
    p+=7u;
  }
  p=skip(p);
  if(fold(ops.ReadByte(p))!=97u||fold(ops.ReadByte(p+1u))!=115u||OriginalVmIdentifierLength(p,ops)!=2u)return false;
  r.category=skip(p+2u);r.category_length=OriginalVmIdentifierLength(r.category,ops);
  if(r.category_length>=100u)return false;
  r.end=r.category+r.category_length;result=r;return true;
}
// Guarded 826EC3F8 composition. Private original temporary allocation
// is replaced with caller scratch; descriptor and value use recovered
// pools. The cursor stays unchanged on failure.
// Caller supplies stable NUL-terminated input and nonaliasing scratch.
// Transfer callback consumes the descriptor only on true; it is invoked
// even if allocating the value failed, matching original ownership timing.
// Failed transfer rolls back both fresh objects (no external callbacks).
template<class Ops,class ObserverOps,class Transfer> std::uint32_t ParseGuardedVmResourceExpressionWithTransfer(std::uint32_t cursor,std::uint32_t scratch,std::uint32_t capacity,Ops& ops,ObserverOps& observer_ops,Transfer transfer){
  if(!cursor||!scratch)return 0u;
  const auto text=ops.ReadWord(cursor);if(!text)return 0u;
  OriginalVmResourceExpression r;
  if(!ScanOriginalVmResourceExpression(text,r,ops)||!r.category_length)return 0u;
  const auto overhead=r.category_length+2u;
  if(capacity<overhead||r.path_length>capacity-overhead)return 0u;
  const auto category=scratch+r.path_length+1u;
  for(std::uint32_t i=0;i<r.path_length;++i)ops.WriteByte(scratch+i,ops.ReadByte(r.path+i));
  ops.WriteByte(scratch+r.path_length,0u);
  for(std::uint32_t i=0;i<r.category_length;++i)ops.WriteByte(category+i,ops.ReadByte(r.category+i));
  ops.WriteByte(category+r.category_length,0u);
  const auto descriptor=CreateGuardedVmResourceDescriptor(scratch,category,ops);
  if(!descriptor)return 0u;
  const auto p=ops.AllocateVmValue(24u,24u);
  if(p)InitializeOriginalVmDerivedReference(p,0u,ops.ReadWord(descriptor+4u),ops);
  if(!transfer(descriptor)){
    ReleaseOriginalVmResourceDescriptor(descriptor,ops);
    if(p){
      // Original derived/base destructor's ownerless branch.
      ops.WriteWord(p,0x82072db8u);ops.WriteWord(0x82ed3130u,ops.ReadWord(0x82ed3130u)-1u);
      ops.WriteWord(p,0x82001cf8u);ops.WriteWord(0x82ed2ea0u,ops.ReadWord(0x82ed2ea0u)-1u);
      ops.WriteWord(p,0x82001288u);ops.ReleaseVmValue(p,24u,24u);
    }
    return 0u;
  }
  if(!p)return 0u;
  SetOriginalVmReferencePath(p,scratch,observer_ops);ops.WriteWord(cursor,r.end);return p;
}
template<class Ops,class ObserverOps> std::uint32_t ParseGuardedVmResourceExpression(std::uint32_t cursor,std::uint32_t scratch,std::uint32_t capacity,Ops& ops,ObserverOps& observer_ops){
  return ParseGuardedVmResourceExpressionWithTransfer(cursor,scratch,capacity,ops,observer_ops,[&](std::uint32_t descriptor){ReleaseOriginalVmResourceDescriptor(descriptor,ops);return true;});
}
// Explicit host-owned descriptor list. Its element destruction is NOT
// the polymorphic 826EC130 routine. The list and its elements are live,
// uniquely owned, initialized and disjoint from input, cursor and scratch.
// The extra four-byte slot holds the append source during list growth.
template<class Ops,class ObserverOps> std::uint32_t ParseGuardedVmOwnedResourceExpression(std::uint32_t cursor,std::uint32_t scratch,std::uint32_t capacity,std::uint32_t list,std::uint32_t slot,Ops& ops,ObserverOps& observer_ops){
  if(!list||!slot)return 0u;
  return ParseGuardedVmResourceExpressionWithTransfer(cursor,scratch,capacity,ops,observer_ops,[&](std::uint32_t descriptor){
    ops.WriteWord(slot,descriptor);return InsertOriginalVmPointerList(list,slot,ops.ReadWord(list+4u),1u,ops);
  });
}
template<class Ops> void ClearGuardedVmResourceDescriptorList(std::uint32_t list,Ops& ops){
  const auto base=ResolveOriginalVmPointerListToken(ops.ReadWord(list),ops),n=ops.ReadWord(list+4u);
  for(std::uint32_t i=0;i<n;++i){const auto descriptor=ops.ReadWord(base+4u*i);if(descriptor)ReleaseOriginalVmResourceDescriptor(descriptor,ops);}
  ResizeOriginalVmPointerList(list,0u,0u,ops);
}
} // namespace hulk::eor::source_fields
