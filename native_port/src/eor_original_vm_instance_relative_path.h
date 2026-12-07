#pragma once
#include "eor_original_vm_instance_path.h"

namespace hulk::eor::source_fields {
inline std::uint32_t OriginalVmPathLower(std::uint32_t c){return c>=65u&&c<=90u?c+32u:c;}
// USA 826BBE10. Optional single leading dot per cursor, ASCII case
// fold, matching whole segments only. Failure leaves both cursors intact.
// Both cursors and their NUL-terminated text must be live and disjoint.
template<class Ops> bool MatchOriginalVmInstanceSegment(std::uint32_t& left,std::uint32_t& right,Ops& ops){
  auto a=left,b=right;if(ops.ReadByte(a)==46u)++a;if(ops.ReadByte(b)==46u)++b;
  for(;;){const auto x=ops.ReadByte(a),y=ops.ReadByte(b);if(!x||!y||x==46u||y==46u||OriginalVmPathLower(x)!=OriginalVmPathLower(y))break;++a;++b;}
  const auto x=ops.ReadByte(a),y=ops.ReadByte(b);
  if(a==left||(x&&x!=46u)||(y&&y!=46u))return false;
  left=a;right=b;return true;
}
// USA 826BC2A8. Signed positive count; each failed prepend is skipped.
template<class Ops> void PrependOriginalVmInstanceParents(std::uint32_t slot,std::uint32_t count,Ops& ops){
  if(count>0x7fffffffu)return;
  for(std::uint32_t i=0;i<count;++i)PrependOriginalVmInstanceNode(slot,0u,ops);
}
// USA 826BC588. Exactly one node containing the initialized this ID.
// Empty chain returns false, including before identifier startup.
template<class Ops> bool IsOriginalVmThisPath(std::uint32_t object,Ops& ops){
  const auto last=ops.ReadWord(object+20u);
  return last&&ops.ReadWord(last+4u)==last&&ops.ReadWord(last)==ops.ReadWord(0x82ed2de8u);
}
// USA 826BC5F0: reverse traversal helper; first argument is unused.
template<class Ops> std::uint32_t PreviousOriginalVmInstanceNode(std::uint32_t node,Ops& ops){return node?ops.ReadWord(node+8u):0u;}
// USA 826BC6A0. Build a relative reference from source to destination.
// Scratch is a private readable/writable word; inputs stable and NUL
// terminated, lengths/counts within INT_MAX. No owner resolution implied.
// Preserve original distinct assignment/parser grammar and failed allocation
// behaviour, including repeated clear in the absolute assignment fallback.
template<class Ops> void BuildOriginalVmRelativeInstancePath(std::uint32_t object,std::uint32_t source,std::uint32_t destination,std::uint32_t scratch,Ops& ops){
  const auto strip=[&](std::uint32_t p){if(p){constexpr char prefix[]="this.";for(unsigned i=0;i<5;++i)if(OriginalVmPathLower(ops.ReadByte(p+i))!=static_cast<std::uint32_t>(prefix[i]))return p;return p+5u;}return p;};
  const auto self=[&](std::uint32_t p){constexpr char name[]="this";for(unsigned i=0;i<5;++i)if(OriginalVmPathLower(ops.ReadByte(p+i))!=static_cast<std::uint32_t>(name[i]))return false;return true;};
  const auto parents=[&](std::uint32_t p){std::uint32_t count=1;for(;ops.ReadByte(p);++p)if(ops.ReadByte(p)==46u)++count;PrependOriginalVmInstanceParents(object+20u,count,ops);};
  source=strip(source);destination=strip(destination);
  const auto slot=object+20u;ClearOriginalVmInstanceNodes(slot,ops);
  if(!destination||!ops.ReadByte(destination))return;
  if(!source||!ops.ReadByte(source)||self(source)){AssignOriginalVmInstancePath(object,destination,ops);return;}
  if(self(destination)){parents(source);return;}
  auto a=source,b=destination;std::uint32_t common=0;
  while(MatchOriginalVmInstanceSegment(a,b,ops))++common;
  if(!common){parents(a);ParseOriginalVmInstancePath(slot,b,scratch,ops);return;}
  const auto x=ops.ReadByte(a),y=ops.ReadByte(b);
  if(!x&&!y){PrependOriginalVmInstanceNode(slot,ops.ReadWord(0x82ed2de8u),ops);return;}
  if(!x&&y==46u){ParseOriginalVmInstancePath(slot,b+1u,scratch,ops);return;}
  if(x==46u&&(!y||y==46u)){parents(a+1u);if(y)ParseOriginalVmInstancePath(slot,b+1u,scratch,ops);return;}
  AssignOriginalVmInstancePath(object,destination,ops);
}
} // namespace hulk::eor::source_fields
