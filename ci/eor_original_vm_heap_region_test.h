#pragma once
#include "eor_original_vm_managed_heap.h"
#include <algorithm>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmHeapRegion(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::vector<unsigned char> mem=std::vector<unsigned char>(0x400000u,0xa5u);
    U count=0,lock44=0,lock72=0,foreign_frees=0;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadByte(U a){if(a==0x82ed2ac0u)return 1u;Check(a>=0x1000u&&a<mem.size());return mem[a];}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){if(a==0x82ed31b8u)return count;return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){Check(a>=0x1000u&&a<mem.size());mem[a]=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){if(a==0x82ed31b8u){count=v;return;}WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    void ZeroVmHeapBytes(U a,U n){Check(a>=0x1000u&&a<=mem.size()&&n<=mem.size()-a);std::fill_n(mem.begin()+a,n,0u);}
    void LockVmHeap(U a,U t){Check(t==0xffffffffu);if(a==0x102cu){Check(!lock44);++lock44;}else{Check(a==0x1048u&&!lock72);++lock72;}}
    void UnlockVmHeap(U a){if(a==0x102cu){Check(lock44==1u&&!lock72);--lock44;}else{Check(a==0x1048u&&lock72==1u);--lock72;}}
    U CarveVmArenaBlock(U a,U p,U n,U node,U m){return CarveOriginalVmArenaBlock(a,p,n,node,m,*this);}
    void ReleaseVmArenaAllocation(U a,U p){(void)ReleaseOriginalVmArenaBlock(a,p,*this);}
    U AllocateVmRaw(U,U,U,U){return 0u;}
    void ReleaseVmRawAllocation(U){std::abort();}
    void ReleaseVmDescriptorPool(U,U,U){++foreign_frees;}
  } ops;
  const auto check=Ops::Check;
  constexpr U h=0x1000u,a=h+4u,scratch=0x2000u,base=0x4001u,bytes=0x30003fu;
  ops.ZeroVmHeapBytes(h,256u);
  InitializeOriginalVmHeapRegion(h,base,bytes,1u,ops);
  const U table=(base+3u)&~3u,start=table+kOriginalVmDescriptorRegionBytes;
  check(ops.ReadWord(h+184u)==table&&ops.ReadWord(h+188u)==table+kOriginalVmDescriptorBytes);
  check(ops.ReadWord(h+196u)==table&&ops.ReadWord(h+192u)==0u&&ops.ReadWord(h+228u)==0u&&!ops.lock44&&!ops.lock72);
  check(ops.ReadWord(h+188u)==start-4u*kOriginalVmDescriptorCount&&ops.ReadWord(start-4u)==0xa5a5a5a5u);
  check(ops.ReadWord(h+104u)==1u&&ops.ReadWord(h+112u)==ops.ReadWord(h+116u));
  for(U i=0;i<kOriginalVmDescriptorCount;++i){const U p=table+12u*i;
    check(ops.ReadWord(p)==(i+1u<kOriginalVmDescriptorCount?p+12u:0u));check(!ops.ReadWord(p+4u)&&!ops.ReadWord(p+8u));
  }
  ops.WriteByte(h,1u);
  OriginalVmManagedHeap<Ops> heap(ops);
  const auto alloc=[&](U n,U align=4u){return heap.AllocateGuarded(h,1u,2u,n,align,0u,0u,scratch);};
  // Failed physical search cannot place a table slot in the small pool.
  check(!alloc(0x10000000u)&&ops.ReadWord(h+196u)==table&&!ops.foreign_frees&&!ops.lock44);
  check(!alloc(32u,65536u)&&!alloc(32u,3u)&&!alloc(0xffffffffu));
  const U initial_free=ops.ReadWord(a),initial_count=ops.count;
  std::vector<U> tokens;tokens.reserve(kOriginalVmDescriptorCount);
  for(U i=0;i<kOriginalVmDescriptorCount;++i){const U d=alloc(8u);check(d==table+12u*i);tokens.push_back(d);
    const U p=ops.ReadWord(d);ops.WriteWord(p,i);ops.WriteWord(p+4u,~i);
  }
  check(!ops.ReadWord(h+196u)&&ops.ReadWord(h+228u)==kOriginalVmDescriptorCount);
  const U head=ops.ReadWord(a),word=ops.ReadWord(head+4u),count=ops.count;
  check(head&&count==initial_count+kOriginalVmDescriptorCount);
  check(!alloc(8u)&&ops.ReadWord(a)==head&&ops.ReadWord(head+4u)==word&&ops.count==count&&ops.ReadWord(h+228u)==kOriginalVmDescriptorCount&&!ops.foreign_frees&&!ops.lock44);
  for(U i=kOriginalVmDescriptorCount;i;){--i;const U d=tokens[i],p=ops.ReadWord(d);check(ops.ReadWord(p)==i&&ops.ReadWord(p+4u)==~i);heap.Release(h,d);}
  check(ops.ReadWord(a)==initial_free&&ops.ReadWord(h+196u)==table&&!ops.ReadWord(h+228u)&&!ops.foreign_frees&&!ops.lock44);
  for(U i=0;i<kOriginalVmDescriptorCount;++i){const U p=table+12u*i;check(ops.ReadWord(p)==(i+1u<kOriginalVmDescriptorCount?p+12u:0u)&&!ops.ReadHalf(p+8u));}
  const U again=alloc(8u);check(again==table);heap.Release(h,again);
  check(!ops.ReadWord(h+228u)&&!ops.lock44);
}
