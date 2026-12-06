#pragma once
#include "eor_original_vm_instance_reference.h"
#include <span>

namespace hulk::eor::source_fields {
// USA 826BC608: count followed by reverse-chain payloads, all word
// transfers through archive virtual slot +12. Scratch is one word.
// Complete synchronous transfers, valid exclusive chain, no reentry.
template<class Ops> void WriteOriginalVmInstanceChain(std::uint32_t archive,std::uint32_t slot,std::uint32_t scratch,Ops& ops){
  const auto emit=[&](std::uint32_t v){ops.WriteWord(scratch,v);ops.CallVmArchiveWrite(ops.ReadWord(ops.ReadWord(archive)+12u),archive,scratch,4u);};
  emit(CountOriginalVmInstanceNodes(slot,ops));
  for(auto p=ops.ReadWord(slot);p;p=ops.ReadWord(p+8u))emit(ops.ReadWord(p));
}
// 826BC0E8: clear old chain BEFORE reading count, then prepend each
// transferred identifier. Original continues after allocation failures.
// Two writable scratch words, trusted finite count and complete transfers
// required. No EOF, byte order, or malformed archive guarantees.
template<class Ops> void ReadOriginalVmInstanceChain(std::uint32_t archive,std::uint32_t slot,std::uint32_t scratch,Ops& ops){
  ClearOriginalVmInstanceNodes(slot,ops);
  const auto read=[&](std::uint32_t p){ops.CallVmArchiveRead(ops.ReadWord(ops.ReadWord(archive)+8u),archive,p,4u);};
  read(scratch);
  while(ops.ReadWord(scratch)){
    ops.WriteWord(scratch,ops.ReadWord(scratch)-1u);read(scratch+4u);
    PrependOriginalVmInstanceNode(slot,ops.ReadWord(scratch+4u),ops);
  }
}
// 826BC930 / 826BC428: archive field +16 precedes chain. This field
// must have been initialized by a caller or a successful archive read.
// Owner +12 and observer +8 are not changed, no notification is sent.
template<class Ops> void WriteOriginalVmInstanceArchive(std::uint32_t p,std::uint32_t archive,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch,ops.ReadWord(p+16u));
  ops.CallVmArchiveWrite(ops.ReadWord(ops.ReadWord(archive)+12u),archive,scratch,4u);
  WriteOriginalVmInstanceChain(archive,p+20u,scratch,ops);
}
template<class Ops> void ReadOriginalVmInstanceArchive(std::uint32_t p,std::uint32_t archive,std::uint32_t scratch,Ops& ops){
  ops.CallVmArchiveRead(ops.ReadWord(ops.ReadWord(archive)+8u),archive,p+16u,4u);
  ReadOriginalVmInstanceChain(archive,p+20u,scratch,ops);
}
// Native import from a caller-decoded complete record, not an archive
// backend. Validate count before allocating. No partial object escapes.
// Caller owns the returned unresolved instance; +16 is initialized here.
template<class Ops> std::uint32_t CreateGuardedVmInstanceFromArchiveWords(std::span<const std::uint32_t> words,Ops& ops){
  if(words.size()<2u||words.size()-2u!=words[1])return 0u;
  const auto p=CreateGuardedVmInstanceReference(false,ops);if(!p)return 0u;
  ops.WriteWord(p+16u,words[0]);
  for(std::size_t i=2u;i<words.size();++i){
    if(!PrependOriginalVmInstanceNode(p+20u,words[i],ops)){
      DeleteOriginalVmInstanceReference(p,1u,ops,[](auto,auto,auto){});return 0u;
    }
  }
  return p;
}
} // namespace hulk::eor::source_fields
