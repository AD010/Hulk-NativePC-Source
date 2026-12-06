#pragma once
#include "eor_anim_pool_manager.h"
#include "eor_original_vm_pool_sweep.h"

namespace hulk::eor::source_fields {
// USA 82738E38. CRT on-exit registry, lock number 8. The size and
// realloc calls are the original 82743BD8 and 82743A30 boundaries.
// Requires an initialized, word-aligned table and valid CRT ownership.
// Do not replace the native CRT registry with source-address tokens.
template<class Ops> std::uint32_t RegisterOriginalVmExit(std::uint32_t callback,Ops& ops){
  constexpr std::uint32_t base_slot=0x830eb794u,end_slot=0x830eb790u;
  ops.LockVmExitRegistry(8u);
  const auto result=[&]()->std::uint32_t{
    const auto base=ops.ReadWord(base_slot);auto end=ops.ReadWord(end_slot);
    if(end<base)return 0u;
    const auto used=end-base,need=used+4u;
    if(need<4u)return 0u;
    const auto capacity=ops.VmExitRegistrySize(base);
    if(capacity<need){
      const auto grow=capacity+(capacity<2048u?capacity:2048u);
      auto relocated=grow>=capacity?ops.ReallocateVmExitRegistry(base,grow):0u;
      if(!relocated){
        const auto fallback=capacity+16u;
        if(fallback<capacity)return 0u;
        relocated=ops.ReallocateVmExitRegistry(base,fallback);
        if(!relocated)return 0u;
      }
      ops.WriteWord(base_slot,relocated);
      end=relocated+(used&~3u);
    }
    ops.WriteWord(end,callback);ops.WriteWord(end_slot,end+4u);
    return callback;
  }();
  ops.UnlockVmExitRegistry(8u);return result;
}
// USA 82738F40: return 0 for nonzero registration result, -1 otherwise.
template<class Ops> std::int32_t RegisterOriginalVmExitStatus(std::uint32_t callback,Ops& ops){
  return RegisterOriginalVmExit(callback,ops)?0:-1;
}
// USA 826B22B8 and exit thunk 82CC0710. 826D5620 is a literal blr.
// Original shutdown destroys only metadata storage and clears +2844;
// it neither sweeps the 53 class chains nor unpublishes the singleton.
// The caller must finish all live pool use before this terminal operation.
template<class Ops> void DestroyOriginalVmPoolManager(std::uint32_t manager,Ops& ops){
  ops.WriteWord(0x82ed2844u,0u);
  DestroyOriginalVmPoolStorage(manager+224u,ops);
}
template<class Ops> void ShutdownOriginalVmPoolManager(Ops& ops){
  DestroyOriginalVmPoolManager(0x82ed2848u,ops);
}
} // namespace hulk::eor::source_fields
