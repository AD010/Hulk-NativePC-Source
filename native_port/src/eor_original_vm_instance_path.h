#pragma once
#include "eor_original_vm_instance_reference.h"

namespace hulk::eor::source_fields {
// USA 826B4760: unlike the NUL-terminated identifier helper, this
// processes exactly length bytes, including embedded zero. Caller must
// provide a readable first byte even for length zero, and length <= INT_MAX.
template<class Ops> std::uint32_t HashOriginalVmInstanceSegment(std::uint32_t text,std::uint32_t length,Ops& ops){
  const auto first=ops.ReadByte(text);
  auto state=first>=48u&&first<=57u?0xd6295c17u:0xffffffffu;
  for(std::uint32_t i=0;i<length;++i){
    auto c=ops.ReadByte(text+i);
    if(c>=97u&&c<=122u)c-=32u;
    else if(!((c>=65u&&c<=90u)||(c>=48u&&c<=57u)))c=95u;
    state=(state>>8u)^kOriginalVmIdentifierTable[(state^c)&255u];
  }
  return ~state;
}
// 826BBF50: optional single leading dot, then consume up to a dot/NUL.
// Zero return (empty segment OR hash zero) is distinct from cursor advance.
template<class Ops> std::uint32_t ReadOriginalVmInstancePathSegment(std::uint32_t cursor,Ops& ops){
  auto p=ops.ReadWord(cursor);if(!p)return 0u;
  if(ops.ReadByte(p)==46u)++p;
  const auto start=p;
  while(ops.ReadByte(p)&&ops.ReadByte(p)!=46u)++p;
  const auto id=p!=start?HashOriginalVmInstanceSegment(start,p-start,ops):0u;
  if(ops.ReadByte(p)==46u)++p;
  ops.WriteWord(cursor,p);return id;
}
// 826BC500: append to existing slot by prepending each parsed node.
// Leading carets become zero identifiers; stop at the first zero hash.
// scratch is a private word, disjoint from the object and input.
template<class Ops> void ParseOriginalVmInstancePath(std::uint32_t slot,std::uint32_t text,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch,text);
  while(ops.ReadByte(text)==94u){PrependOriginalVmInstanceNode(slot,0u,ops);++text;}
  ops.WriteWord(scratch,text);
  while(const auto id=ReadOriginalVmInstancePathSegment(scratch,ops))PrependOriginalVmInstanceNode(slot,id,ops);
}
// 826BC190: clears previous chain even for null input. ASCII case-insensitive
// optional "this." prefix; only initial carets are special. A segment
// starting with literal '0' terminates; empty interior segments are hashed
// with length zero and prepended, unlike 826BC500. Allocation failure skips
// the node and parsing continues. Does not alter owner/observer/+16.
template<class Ops> void AssignOriginalVmInstancePath(std::uint32_t object,std::uint32_t text,Ops& ops){
  const auto slot=object+20u;ClearOriginalVmInstanceNodes(slot,ops);
  if(!text||!ops.ReadByte(text))return;
  constexpr char prefix[]="this.";bool self=true;
  for(std::uint32_t i=0;i<5u;++i){
    auto c=ops.ReadByte(text+i);if(c>=65u&&c<=90u)c+=32u;
    if(c!=static_cast<std::uint32_t>(prefix[i])){self=false;break;}
  }
  if(self)text+=5u;
  while(ops.ReadByte(text)==94u){PrependOriginalVmInstanceNode(slot,0u,ops);++text;}
  if(!ops.ReadByte(text))return;
  for(;;){
    if(ops.ReadByte(text)==48u)return;
    auto end=text;while(ops.ReadByte(end)&&ops.ReadByte(end)!=46u)++end;
    const bool more=ops.ReadByte(end)==46u;
    PrependOriginalVmInstanceNode(slot,HashOriginalVmInstanceSegment(text,end-text,ops),ops);
    if(!more)return;
    text=end+1u;
  }
}
} // namespace hulk::eor::source_fields
