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
#include "eor_original_vm_heap_backend.h"
#include "eor_original_vm_value_conversion.h"

namespace hulk::eor::source_fields {
// Source-address adapter for the observed 826B29A0/826B2720 pool ABI
// and 826BB478/826BA128 string heap ABI. The second pool argument is
// a bucket, not alignment. Scratch is two caller-owned words. The
// ordinary entrypoints retain original failure and alias preconditions.
// No live game ABI, native concurrency or host pointer claim.
template<class Ops,class Heap> class OriginalVmValueHeap {
  Ops& ops_;
  Heap& heap_;
  std::uint32_t manager_,scratch_;
 public:
  OriginalVmValueHeap(Ops& ops,Heap& heap,std::uint32_t manager,std::uint32_t scratch)
      :ops_(ops),heap_(heap),manager_(manager),scratch_(scratch){}
  std::uint32_t ReadByte(std::uint32_t a){return ops_.ReadByte(a);}
  std::uint32_t ReadHalf(std::uint32_t a){return ops_.ReadHalf(a);}
  std::uint32_t ReadWord(std::uint32_t a){return ops_.ReadWord(a);}
  void WriteByte(std::uint32_t a,std::uint32_t v){ops_.WriteByte(a,v);}
  void WriteHalf(std::uint32_t a,std::uint32_t v){ops_.WriteHalf(a,v);}
  void WriteWord(std::uint32_t a,std::uint32_t v){ops_.WriteWord(a,v);}
  std::uint32_t AllocateVmValue(std::uint32_t n,std::uint32_t b){return heap_.AcquireSmallPool(n,b);}
  void ReleaseVmValue(std::uint32_t p,std::uint32_t n,std::uint32_t b){heap_.ReleaseSmallPool(p,n,b);}
  std::uint32_t AllocateVmStringPool(std::uint32_t n,std::uint32_t b){return AllocateVmValue(n,b);}
  void ReleaseVmStringPool(std::uint32_t p,std::uint32_t n,std::uint32_t b){ReleaseVmValue(p,n,b);}
  std::uint32_t AllocateVmStringHeap(std::uint32_t f,std::uint32_t s,std::uint32_t n){return heap_.Allocate(manager_,f,s,n,4u,0u,0u,scratch_);}
  void ReleaseVmStringHeap(std::uint32_t p){heap_.Release(manager_,p);}
  // 826BB4A0: metadata arguments zero and four-byte alignment.
  // Guarded allocation for pointer-list growth.
  std::uint32_t AllocateVmPointerListStorage(std::uint32_t n){return heap_.AllocateGuarded(manager_,0u,0u,n,4u,0u,0u,scratch_);}
  void ReleaseVmPointerListStorage(std::uint32_t p){heap_.Release(manager_,p);}
  void CopyVmStringBytes(std::uint32_t d,std::uint32_t s,std::uint32_t n){for(std::uint32_t i=0;i<n;++i)WriteByte(d+i,ReadByte(s+i));}
  void AssignVmStringStorage(std::uint32_t slot,std::uint32_t text,std::uint32_t length){AssignOriginalVmStringStorage(slot,text,length,*this);}
  void CallVmStringFormatter(std::uint32_t method,std::uint32_t value,std::uint32_t buffer,std::uint32_t limit){
    // Actual USA byte vtable 82000500 +52 resolves to 826B36A0.
    if(method==0x826b36a0u)FormatOriginalVmByteValue(value,buffer,limit,*this);
    else ops_.CallVmStringFormatter(method,value,buffer,limit);
  }
  // Deliberate non-matching, serialized-call policy. Acquire and copy
  // before clearing the old token; a failed allocation leaves it intact.
  // Source must be valid and stable throughout allocation/copy; no claim
  // for arbitrary invalid pointers or exceptions from the address space.
  bool TryAssignString(std::uint32_t slot,std::uint32_t text,std::uint32_t length){
    if(!length){ClearOriginalVmStringStorage(slot,*this);return true;}
    if(!text||length>0x7fffffefu)return false;
    const auto size=length+1u;
    std::uint32_t token,dst;
    if(size<=126u){
      const auto rounded=(size+9u)&~7u;
      const auto base=AllocateVmStringPool(rounded,rounded%53u);
      if(!base)return false;
      WriteHalf(base,rounded);token=dst=base+2u;
    }else{
      token=heap_.AllocateGuarded(manager_,0u,0u,size,4u,0u,0u,scratch_);
      if(!token)return false;
      dst=ResolveOriginalVmString(token,*this);
    }
    CopyVmStringBytes(dst,text,length);WriteByte(dst+length,0u);
    ClearOriginalVmStringStorage(slot,*this);WriteWord(slot,token);
    return true;
  }
  // A bounded safe alternative to the original byte conversion. Only
  // exact known byte vtable is accepted; other classes require their ABI.
  std::uint32_t ConvertKnownByteGuarded(std::uint32_t source,std::uint32_t type){
    if(ReadWord(source)!=0x82000500u)return 0u;
    const auto tag=type&255u;
    if(tag!=0x69u&&tag!=0x73u)return 0u;
    const auto p=AllocateVmValue(16u,16u);
    if(!p)return 0u;
    if(tag==0x69u){InitializeOriginalVmScalarValue(p,false,*this);WriteWord(p+12u,ReadByte(source+12u));return p;}
    InitializeOriginalVmStringValue(p,0u,*this);
    const bool truth=ReadByte(source+12u)!=0u;
    if(TryAssignString(p+12u,truth?0x82000654u:0x820474f4u,truth?4u:5u))return p;
    DeleteOriginalVmStringValue(p,1u,*this);return 0u;
  }
};
} // namespace hulk::eor::source_fields
