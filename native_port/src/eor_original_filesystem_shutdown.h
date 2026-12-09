#pragma once
#include "eor_original_filesystem_shared_buffer.h"

namespace hulk::eor::source_fields {
// USA 826F4798. The original mode-node branch at 826F48DC releases
// the optional name tree and mode record, then branches from 826F4904
// back to 826F48DC without advancing r29. Do not execute that loop.
// Advance through all mode nodes and retire the actual 32-byte name
// nodes and owned strings, leaving factory pointers untouched.
// Caller must exclude new admissions, all stream operations and registry
// mutations throughout shutdown. This is not a thread-join primitive.
template<unsigned Depth,class Ops> void RetireOriginalFileSystemFactoryTree(std::uint32_t table,Ops& ops){
  static_assert(Depth<4u);
  OriginalOwnerRegistryStorage<Ops> ints(ops);
  for(auto node=ops.ReadWord(table);node;node=ops.ReadWord(node+16u)){
    const auto record=ops.ReadWord(node+24u),child=ops.ReadWord(record+4u);
    if(child){
      if constexpr(Depth==3u){
        OriginalFileSystemNameStorage<Ops> names(ops);names.ClearRegistryTable(child);
      }else RetireOriginalFileSystemFactoryTree<Depth+1u>(child,ops);
      ops.CallOriginalFileSystemFreeRecord(child);
    }
    ops.CallOriginalFileSystemFreeRecord(record);
  }
  ints.ClearRegistryTable(table);
}
// Source teardown clears the stream list without closing payloads. Native
// admission refuses an active list or borrowed buffer rather than leaking
// streams or freeing a buffer in use. All records must have unique owners.
// Return false without mutation if quiescence checks fail. The caller owns
// the enclosing singleton lifetime; this does not reset its global pointer.
template<class Ops> bool DestroyQuiescentOriginalFileSystem(std::uint32_t fs,Ops& ops){
  const auto buffer=ops.ReadWord(fs+56u);
  if(ops.ReadWord(fs+20u)||(buffer&&ops.ReadWord(buffer+24u)))return false;
  ops.WriteWord(fs,0x82073a30u);
  RetireOriginalFileSystemFactoryTree<0u>(fs+4u,ops);
  if(buffer){DestroyOriginalSharedFileBuffer(buffer,ops);ops.ReleaseVmValue(buffer,28u,28u);}
  ops.WriteWord(fs+56u,0u);
  // 826D5620 is a literal blr. Preserve the subsequent list and tree clear.
  ClearOriginalEmitterQueue(fs+20u,ops);
  OriginalOwnerRegistryStorage<Ops> ints(ops);ints.ClearRegistryTable(fs+4u);
  return true;
}
} // namespace hulk::eor::source_fields
