#pragma once
#include "eor_original_vm_pool_shutdown.h"
#include "eor_original_vm_heap_backend.h"
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <vector>

inline void TestOriginalVmPoolShutdown(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> bytes;
    U lock_init=0,registry_lock=0,registry_capacity=4,shutdown_calls=0,small_depth=0,max_depth=0,lock44=0,lock72=0;
    U invalid_address=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){if(a<0x1000u){invalid_address=a;throw std::out_of_range("source address");}return bytes.at(a);}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){bytes.at(a)=v&255u;}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    void ZeroMemory(U a,U n){for(U i=0;i<n;++i)WriteByte(a+i,0u);}
    void InitializePoolLock(U a){Check(a==0x82ed293cu);++lock_init;}
    void LockVmExitRegistry(U n){Check(n==8u&&!registry_lock);++registry_lock;}
    void UnlockVmExitRegistry(U n){Check(n==8u&&registry_lock==1u);--registry_lock;}
    U VmExitRegistrySize(U a){Check(a==0x3000u||a==0x3100u);return registry_capacity;}
    U ReallocateVmExitRegistry(U a,U n){Check(a==0x3000u&&n==8u);registry_capacity=n;WriteWord(0x3100u,ReadWord(a));return 0x3100u;}
    void RegisterPoolShutdown(U callback){Check(!RegisterOriginalVmExitStatus(callback,*this));++shutdown_calls;}
    U ResolveVmPoolManager(){return hulk::eor::shared_anim::AcquireOriginalPoolManager(*this);}
    void LockVmHeap(U a,U t){if(a==0x82ed293cu){Check(t==0u||t==0xffffffffu);++small_depth;if(small_depth>max_depth)max_depth=small_depth;}else if(a==0x102cu){Check(!lock44&&(t==0xffffffffu||(t==0u&&lock72)));++lock44;}else{Check(a==0x1048u&&t==0xffffffffu&&!lock72);++lock72;}}
    void UnlockVmHeap(U a){if(a==0x82ed293cu){Check(small_depth!=0u);--small_depth;}else if(a==0x102cu){Check(lock44==1u);--lock44;}else{Check(a==0x1048u&&lock72==1u);--lock72;}}
    void MoveVmArenaBytes(U d,U s,U n){std::vector<U> copy;for(U i=0;i<n;++i)copy.push_back(ReadByte(s+i));for(U i=0;i<n;++i)WriteByte(d+i,copy[i]);}
    void ReleaseVmRawAllocation(U p){OriginalVmHeapArenaBackend<Ops,true,true>(*this,0x1000u).ReleaseVmRawAllocation(p);}
  };
  const auto check=Ops::Check;
  constexpr U h=0x1000u,a=h+4u,m=0x82ed2848u,start=0x4000u,end=0xd000u;
  for(U trial=0;trial<3u;++trial){
    Ops ops;
    for(U p=0x1000u;p<end;++p)ops.bytes[p]=0u;
    for(U p=0x82ed2840u;p<0x82ed2964u;++p)ops.bytes[p]=0u;
    for(U p=0x82ed31b8u;p<0x82ed31bcu;++p)ops.bytes[p]=0u;
    for(U p=0x830eb790u;p<0x830eb798u;++p)ops.bytes[p]=0u;
    ops.bytes[0x82ed2ac0u]=1u;
    ops.WriteWord(0x830eb794u,0x3000u);ops.WriteWord(0x830eb790u,0x3000u);
    OriginalVmHeapArenaBackend<Ops,true,true> heap(ops,h);
    InitializeOriginalVmArena(a,start,end-start,ops);ops.WriteWord(h+108u,64u);ops.WriteWord(h+120u,end);
    if(trial==0u){
      const U p=heap.AcquireSmallPool(128u,7u);check(p&&ops.ReadWord(0x82ed2840u)==m&&ops.ReadWord(0x82ed2844u)==1u);
      check(ops.lock_init==1u&&ops.shutdown_calls==1u&&ops.ReadWord(0x3000u)==0x82cc0710u);
      check(!RegisterOriginalVmExitStatus(0x12345678u,ops)&&ops.ReadWord(0x830eb794u)==0x3100u&&ops.ReadWord(0x830eb790u)==0x3108u);
      check(ops.ReadWord(0x3100u)==0x82cc0710u&&ops.ReadWord(0x3104u)==0x12345678u);
      heap.ReleaseSmallPool(p,128u,7u);heap.ReclaimHeap(h,1u,1u);
      check(ops.ReadWord(m+220u)==0u&&ops.ReadWord(m+236u)==0u&&ops.ReadWord(h+104u)==0u);
      ShutdownOriginalVmPoolManager(ops);
      check(ops.ReadWord(0x82ed2844u)==0u&&ops.ReadWord(0x82ed2840u)==m);
      check(!ops.small_depth&&!ops.lock44&&!ops.lock72&&!ops.registry_lock&&ops.lock_init==1u&&ops.shutdown_calls==1u);
    }else if(trial==1u){
      // Force an impossible allocation in the connected backend, not a
      // fabricated raw-allocation result. Nested sweep clears the cache.
      // Checked address access makes the original invalid retry observable.
      bool fault=false;
      try{(void)heap.AcquireSmallPool(0x10000000u,1u);}catch(const std::out_of_range&){fault=true;}
      check(fault&&ops.invalid_address==8u&&ops.max_depth==2u);
      check(ops.ReadWord(m+212u)==0u&&ops.ReadWord(m+220u)==0u&&ops.ReadWord(m+236u)==0u);
      check(ops.small_depth==1u&&!ops.lock44&&!ops.lock72&&!ops.registry_lock);
      // Never dereference a host null pointer or continue the faulted manager.
    }else{
      // Deliberate non-matching policy, for serialized research callers:
      // retain the active cached class during recursively entered sweep.
      OriginalVmHeapArenaBackend<Ops,true,true,true> guarded(ops,h);
      check(guarded.AcquireSmallPool(0x10000000u,1u)==0u);
      check(!ops.invalid_address&&ops.max_depth==2u&&!ops.small_depth&&!ops.lock44&&!ops.lock72);
      check(ops.ReadWord(m+212u)!=0u&&ops.ReadWord(m+220u)==1u&&ops.ReadWord(m+236u)==1u);
      guarded.ReclaimHeap(h,1u,1u);
      check(!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u)&&!ops.ReadWord(h+104u));
      const U p=guarded.AcquireSmallPool(128u,7u);check(p!=0u);
      guarded.ReleaseSmallPool(p,128u,7u);guarded.ReclaimHeap(h,1u,1u);
      check(!ops.small_depth&&!ops.lock44&&!ops.lock72&&!ops.ReadWord(m+220u)&&!ops.ReadWord(h+104u));
    }
  }
}
