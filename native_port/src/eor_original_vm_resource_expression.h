#pragma once
#include "eor_original_vm_resource_descriptor.h"
#include "eor_original_vm_resource_path.h"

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
// Guarded ownerless 826EC3F8 composition. Private original temporary
// allocation is replaced with caller scratch; descriptor and value use
// recovered pools. On failure the cursor stays unchanged and an acquired
// descriptor is released. External descriptor-list ownership is excluded.
// Caller supplies stable NUL-terminated input and nonaliasing scratch.
template<class Ops,class ObserverOps> std::uint32_t ParseGuardedVmResourceExpression(std::uint32_t cursor,std::uint32_t scratch,std::uint32_t capacity,Ops& ops,ObserverOps& observer_ops){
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
  ReleaseOriginalVmResourceDescriptor(descriptor,ops);
  if(!p)return 0u;
  SetOriginalVmReferencePath(p,scratch,observer_ops);ops.WriteWord(cursor,r.end);return p;
}
} // namespace hulk::eor::source_fields
