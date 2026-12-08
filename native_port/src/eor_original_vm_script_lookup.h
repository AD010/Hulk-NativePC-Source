#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826B4B08. Count is an unsigned source-endian halfword. Bucket
// index is unsigned modulo; equal keys are not normalized or truncated.
template<class Ops> std::uint32_t FindOriginalScriptBucket(std::uint32_t table,std::uint32_t id,Ops& ops){
  const auto count=ops.ReadHalf(table+4u);if(!count)return 0u;
  const auto buckets=ops.ReadWord(table);
  for(auto p=ops.ReadWord(buckets+4u*(id%count));p;p=ops.ReadWord(p+12u))if(ops.ReadWord(p)==id)return p;
  return 0u;
}
// USA 826B5020. A node with a nonzero +4 word is a branch; follow
// the chain starting at +12 until its key matches. A leaf returns +8.
// All visited lists must be finite and all nonzero links live.
template<class Ops> std::uint32_t FindOriginalScriptHandler(std::uint32_t table,std::uint32_t id,Ops& ops){
  auto node=FindOriginalScriptBucket(table+8u,id,ops);
  while(node){
    if(!ops.ReadWord(node+4u))return ops.ReadWord(node+8u);
    auto child=ops.ReadWord(node+12u);
    while(child&&ops.ReadWord(child)!=id)child=ops.ReadWord(child+12u);
    node=child;
  }
  return 0u;
}
// USA 825BE6C8 / 82623F50. Search local handler table, then optional
// linked descriptor at +8 and its table at +36. No synthetic fallback.
template<class Ops> std::uint32_t FindOriginalScriptObjectHandler(std::uint32_t object,std::uint32_t id,Ops& ops){
  if(const auto p=FindOriginalScriptHandler(object+68u,id,ops))return p;
  const auto p=ops.ReadWord(object+8u);
  return p?FindOriginalScriptHandler(p+36u,id,ops):0u;
}
// USA 825B9528. Preserve repeated owner+124 / config+24 reads. A
// nonzero qualifier uses bitwise equivalence (NOT xor), not addition.
// Fallback virtual8 returns metadata; its +40 must be a live table.
template<class Ops> std::uint32_t ResolveOriginalScriptMessageHandler(std::uint32_t owner,std::uint32_t request,Ops& ops){
  if(const auto config=ops.ReadWord(owner+124u)){
    if(ops.ReadWord(config+24u)){
      const auto current=ops.ReadWord(owner+124u),id=ops.ReadWord(request),qualifier=ops.ReadWord(current+24u);
      if(const auto p=FindOriginalScriptObjectHandler(current,~(qualifier^id),ops))return p+12u;
    }
    const auto id=ops.ReadWord(request),current=ops.ReadWord(owner+124u);
    if(const auto p=FindOriginalScriptObjectHandler(current,id,ops))return p+12u;
  }
  const auto vt=ops.ReadWord(owner),id=ops.ReadWord(request);
  const auto metadata=ops.CallOriginalScriptMetadata(ops.ReadWord(vt+8u),owner);
  const auto p=FindOriginalScriptHandler(ops.ReadWord(metadata+40u),id,ops);
  return p?p+12u:0u;
}
} // namespace hulk::eor::source_fields
