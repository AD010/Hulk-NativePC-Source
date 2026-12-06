#pragma once
#include "eor_original_vm_arena_blocks.h"
#include "eor_original_vm_arena_search.h"
#include "eor_original_vm_value_mutation.h"
#include "eor_original_vm_heap_region.h"

namespace hulk::eor::source_fields {
// Compose 826BA798/826B9FA0 with the recovered 826CE6A8/826CE460.
// The caller owns the address space, raw heap, descriptor pool and locks.
// This adapter preserves original failure behavior; not a host pointer ABI.
template<class Ops> class OriginalVmManagedHeap {
  Ops& ops_;
 public:
  explicit OriginalVmManagedHeap(Ops& ops):ops_(ops){}
  std::uint32_t ReadWord(std::uint32_t a){return ops_.ReadWord(a);}
  std::uint32_t ReadByte(std::uint32_t a){return ops_.ReadByte(a);}
  void WriteWord(std::uint32_t a,std::uint32_t v){ops_.WriteWord(a,v);}
  void WriteHalf(std::uint32_t a,std::uint32_t v){ops_.WriteHalf(a,v);}
  void LockVmHeap(std::uint32_t a,std::uint32_t t){ops_.LockVmHeap(a,t);}
  void UnlockVmHeap(std::uint32_t a){ops_.UnlockVmHeap(a);}
  std::uint32_t AllocateVmRaw(std::uint32_t n,std::uint32_t a,std::uint32_t m,std::uint32_t e){return ops_.AllocateVmRaw(n,a,m,e);}
  void ReleaseVmRawAllocation(std::uint32_t a){ops_.ReleaseVmRawAllocation(a);}
  void ReleaseVmDescriptorPool(std::uint32_t a,std::uint32_t n,std::uint32_t b){ops_.ReleaseVmDescriptorPool(a,n,b);}
  std::uint32_t CarveVmArenaBlock(std::uint32_t a,std::uint32_t p,std::uint32_t n,std::uint32_t node,std::uint32_t m){return CarveOriginalVmArenaBlock(a,p,n,node,m,ops_);}
  void ReleaseVmArenaAllocation(std::uint32_t a,std::uint32_t p){(void)ReleaseOriginalVmArenaBlock(a,p,ops_);}
  std::uint32_t Allocate(std::uint32_t manager,std::uint32_t first,std::uint32_t second,
      std::uint32_t size,std::uint32_t alignment,std::uint32_t metadata,std::uint32_t extra,std::uint32_t scratch){
    return AllocateOriginalVmHeapToken(manager,first,second,size,alignment,metadata,extra,scratch,*this);
  }
  // Explicit non-matching failure policy; original Allocate stays intact.
  std::uint32_t AllocateGuarded(std::uint32_t manager,std::uint32_t first,std::uint32_t second,
      std::uint32_t size,std::uint32_t alignment,std::uint32_t metadata,std::uint32_t extra,std::uint32_t scratch){
    return AllocateGuardedVmHeapToken(manager,first,second,size,alignment,metadata,extra,scratch,*this);
  }
  void Release(std::uint32_t manager,std::uint32_t token){ReleaseOriginalVmHeapToken(manager,token,*this);}
};
} // namespace hulk::eor::source_fields
