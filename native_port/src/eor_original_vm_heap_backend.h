#pragma once
// SOURCE-PROVENANCE QUARANTINE (CP377/CP382, 2026-12-31):
// This is a host-side candidate model with synthetic regression coverage only.
// Earlier CP87-92 retail PPC readers fetched instructions as image[VA-ImageBase]
// from a decrypted PE file image. Their source semantics, code hashes, branch
// traces and PPC-vs-C++ differential totals are withdrawn. Do not treat this
// implementation as USA-equivalent or connect it to live NativePC object/VM
// execution until CP382/CP383 section-correct disassembly, call graph, ABI,
// lifetime, observer dispatch and failure behavior are independently validated.
// The C++ tests remain evidence about this host model, not the retail executable.
#include "eor_anim_heap_dispatch.h"
#include "eor_original_vm_arena_resize.h"
#include "eor_original_vm_managed_heap.h"
#include "eor_original_vm_page_range.h"
#include "eor_original_vm_descriptor_sort.h"
#include "eor_original_vm_pool_lifecycle.h"

namespace hulk::eor::source_fields {
// Connect original raw and page dispatch (826BA6A8/826B9DA8) to
// actual arena search/free/extension, then to managed heap dispatch.
// raw_manager identifies original 82ED2CC8 in the source address space.
// RecoverPageRange selects the verified range/reclaim bodies instead of
// external witnesses. Pool sweep/release and lock imports remain boundaries.
// No host ABI or thread-safety claim.
template<class Ops, bool RecoverPageRange = false, bool RecoverSmallPool = false, bool RetainActivePool = false> class OriginalVmHeapArenaBackend {
  Ops& ops_;
  std::uint32_t raw_manager_;
  bool pool_acquiring_=false;
 public:
  explicit OriginalVmHeapArenaBackend(Ops& ops,std::uint32_t raw_manager):ops_(ops),raw_manager_(raw_manager){}
  std::uint32_t ReadWord(std::uint32_t a){return ops_.ReadWord(a);}
  std::uint32_t ReadByte(std::uint32_t a){return ops_.ReadByte(a);}
  void WriteWord(std::uint32_t a,std::uint32_t v){ops_.WriteWord(a,v);}
  void WriteByte(std::uint32_t a,std::uint32_t v){ops_.WriteByte(a,v);}
  void WriteHalf(std::uint32_t a,std::uint32_t v){ops_.WriteHalf(a,v);}
  void LockVmHeap(std::uint32_t a,std::uint32_t t){ops_.LockVmHeap(a,t);}
  void UnlockVmHeap(std::uint32_t a){ops_.UnlockVmHeap(a);}
  void LockPool(std::uint32_t a,std::uint32_t t){LockVmHeap(a,t);}
  void UnlockPool(std::uint32_t a){UnlockVmHeap(a);}
  std::uint32_t InitializeHeapPageRange(std::uint32_t h,std::uint32_t n){
    if constexpr(RecoverPageRange)return InitializeOriginalVmHeapPageRange(h,n,ops_);
    else return ops_.InitializeHeapPageRange(h,n);
  }
  std::uint32_t ResolveVmPoolManager(){return ops_.ResolveVmPoolManager();}
  // Explicit research entrypoints, not a replacement of live guest calls.
  std::uint32_t AcquireSmallPool(std::uint32_t n,std::uint32_t bucket){
    // Opt-in host policy: nested reclaim must not retire the active cached
    // record. Source-faithful default remains unchanged. This guard is for
    // serialized callers, not a thread-safe native allocator.
    if constexpr(RetainActivePool){
      struct Scope{bool& flag;bool prior;~Scope(){flag=prior;}} scope{pool_acquiring_,pool_acquiring_};
      pool_acquiring_=true;
      return AcquireOriginalVmPoolBlock(ResolveVmPoolManager(),n,bucket,*this);
    }else return AcquireOriginalVmPoolBlock(ResolveVmPoolManager(),n,bucket,*this);
  }
  void ReleaseSmallPool(std::uint32_t p,std::uint32_t n,std::uint32_t bucket){ReleaseOriginalVmPoolBlock(ResolveVmPoolManager(),p,n,bucket,*this);}
  void SweepVmSmallPool(std::uint32_t h,std::uint32_t p){
    if constexpr(RecoverSmallPool){
      if constexpr(RetainActivePool){
        if(pool_acquiring_){SweepOriginalVmSmallPool<true>(ResolveVmPoolManager(),p,*this);return;}
      }
      SweepOriginalVmSmallPool(ResolveVmPoolManager(),p,*this);
    }
    else ops_.SweepVmSmallPool(h,p);
  }
  void ReclaimHeap(std::uint32_t h,std::uint32_t a,std::uint32_t b){
    if constexpr(RecoverPageRange)ReclaimOriginalVmHeapPages(h,a,b,*this);
    else ops_.ReclaimHeap(h,a,b);
  }
  void ReleaseVmDescriptorPool(std::uint32_t d,std::uint32_t n,std::uint32_t b){ops_.ReleaseVmDescriptorPool(d,n,b);}
  std::uint32_t CarveVmArenaBlock(std::uint32_t a,std::uint32_t p,std::uint32_t n,std::uint32_t node,std::uint32_t m){return CarveOriginalVmArenaBlock(a,p,n,node,m,ops_);}
  std::uint32_t CarveHeapPage(std::uint32_t a,std::uint32_t p,std::uint32_t n){return ExtendOriginalVmArenaBlockBackward(a,p,n,ops_);}
  std::uint32_t AllocateGeneralHeap(std::uint32_t a,std::uint32_t n,std::uint32_t al,std::uint32_t m,std::uint32_t e){return SearchOriginalVmArena(a,n,al,m,e,false,*this);}
  std::uint32_t ReleaseGeneralHeap(std::uint32_t a,std::uint32_t p){return ReleaseOriginalVmArenaBlock(a,p,ops_);}
  std::uint32_t AllocateVmRaw(std::uint32_t n,std::uint32_t a,std::uint32_t m,std::uint32_t e){return shared_anim::AllocateOriginalHeapDispatch(raw_manager_,n,a,m,e,*this);}
  void ReleaseVmRawAllocation(std::uint32_t p){(void)shared_anim::ReleaseOriginalHeapDispatch(raw_manager_,p,*this);}
  std::uint32_t Allocate(std::uint32_t manager,std::uint32_t first,std::uint32_t second,std::uint32_t n,std::uint32_t al,std::uint32_t m,std::uint32_t e,std::uint32_t scratch){return OriginalVmManagedHeap<OriginalVmHeapArenaBackend>(*this).Allocate(manager,first,second,n,al,m,e,scratch);}
  // Explicit opt-in for a validated descriptor table and serialized calls.
  std::uint32_t AllocateGuarded(std::uint32_t manager,std::uint32_t first,std::uint32_t second,std::uint32_t n,std::uint32_t al,std::uint32_t m,std::uint32_t e,std::uint32_t scratch){return OriginalVmManagedHeap<OriginalVmHeapArenaBackend>(*this).AllocateGuarded(manager,first,second,n,al,m,e,scratch);}
  void Release(std::uint32_t manager,std::uint32_t token){OriginalVmManagedHeap<OriginalVmHeapArenaBackend>(*this).Release(manager,token);}
};
// USA 826BBBD4..826BBC90: after the original sorted-descriptor
// preparation, relocate each live block and publish changed addresses.
// Preserve callback index and order; callbacks and preparation/finalization
// retain original external ABI. Descriptor array must remain valid.
template<bool RecoverRelocationLists = false,class Ops> void CompactOriginalVmHeap(std::uint32_t manager,Ops& ops) {
  if(ops.ReadByte(0x82ed2ac0u))ops.LockVmHeap(manager+44u,0xffffffffu);
  if constexpr(RecoverRelocationLists)PrepareOriginalVmHeapRelocations(manager,ops);
  else ops.PrepareVmHeapRelocations(manager);
  const auto count=ops.ReadWord(manager+228u);
  auto current=ops.ReadWord(manager+188u);
  const auto end=current+4u*count;
  while(current<end) {
    const auto descriptor=ops.ReadWord(current);
    const auto alignment=ops.ReadHalf(descriptor+8u);
    const auto dest=RealignOriginalVmArenaBlock(manager+4u,ops.ReadWord(descriptor),alignment,ops);
    if(dest!=ops.ReadWord(descriptor)) {
      const auto index=ops.ReadHalf(descriptor+10u);
      ops.WriteWord(descriptor,dest);
      if(index)ops.CallVmRelocation(ops.ReadWord(0x82ed2ac8u+4u*index),descriptor);
    }
    current+=4u;
  }
  if(ops.ReadByte(0x82ed2ac0u))ops.UnlockVmHeap(manager+44u);
  if constexpr(RecoverRelocationLists)FinishOriginalVmHeapRelocations(manager,ops);
  else ops.FinishVmHeapRelocations(manager);
}
} // namespace hulk::eor::source_fields
