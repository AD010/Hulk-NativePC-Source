#pragma once
#include "eor_original_vm_value_mutation.h"
#include "eor_original_vm_arena_blocks.h"

namespace hulk::eor::source_fields {
// USA 826B4440 -> 826B9DA8, including 826B9D50. The original
// high-address path returns a page to manager+112, not to the arena.
// Pointer must be a valid live raw allocation or zero. Lock policy is
// reloaded after mutation, as in the source; no host-pointer casts.
template<class Ops> std::uint32_t ReleaseOriginalVmRawAllocationNative(std::uint32_t manager,std::uint32_t p,Ops& ops){
  if(!p)return 0u;
  if(p>=ops.ReadWord(manager+116u)){
    if(ops.ReadByte(0x82ed2ac0u))ops.LockVmHeap(manager+72u,0xffffffffu);
    ops.WriteWord(p,ops.ReadWord(manager+112u));ops.WriteWord(manager+112u,p);
    if(ops.ReadByte(0x82ed2ac0u))ops.UnlockVmHeap(manager+72u);
    return 4096u;
  }
  if(ops.ReadByte(0x82ed2ac0u))ops.LockVmHeap(manager+44u,0xffffffffu);
  const auto size=ReleaseOriginalVmArenaBlock(manager+4u,p,ops);
  if(ops.ReadByte(0x82ed2ac0u))ops.UnlockVmHeap(manager+44u);
  return size;
}
// Keep the verified heap-token and arena functions as the only storage
// implementation. Underlying source memory and lock services must be
// shared with the original allocator; this adapter creates no storage.
template<class Ops> class OriginalEffectDescriptorBackend {
  using U=std::uint32_t;
  Ops& ops;
 public:
  explicit OriginalEffectDescriptorBackend(Ops& source):ops(source){}
  U ReadWord(U a){return ops.ReadWord(a);}
  U ReadByte(U a){return ops.ReadByte(a);}
  void WriteWord(U a,U v){ops.WriteWord(a,v);}
  void WriteHalf(U a,U v){ops.WriteHalf(a,v);}
  void LockVmHeap(U a,U timeout){ops.LockVmHeap(a,timeout);}
  void UnlockVmHeap(U a){ops.UnlockVmHeap(a);}
  void ReleaseVmArenaAllocation(U arena,U p){(void)ReleaseOriginalVmArenaBlock(arena,p,ops);}
  void ReleaseVmRawAllocation(U p){(void)ReleaseOriginalVmRawAllocationNative(0x82ed2cc8u,p,ops);}
};
// USA 826BA128. Null is a no-op; odd token is a raw address, otherwise
// it is a live 12-byte descriptor. The original manager is fixed.
template<class Ops> void ReleaseOriginalEffectDescriptorNative(std::uint32_t token,Ops& ops){
  OriginalEffectDescriptorBackend<Ops> backend(ops);
  ReleaseOriginalVmHeapToken(0x82ed2cc8u,token,backend);
}
} // namespace hulk::eor::source_fields
