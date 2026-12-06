#pragma once
#include "eor_original_vm_heap_backend.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmPoolSweep(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::array<unsigned char,0xc000> bytes{};
    U count=0,lock44=0,lock72=0,small_lock=0,sweeps=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){if(a==0x82ed2ac0u)return 1u;Check(a>=0x1000u&&a<0xd000u);return bytes[a-0x1000u];}
    U ReadWord(U a){if(a==0x82ed31b8u)return count;U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteWord(U a,U v){if(a==0x82ed31b8u){count=v;return;}Check(a>=0x1000u&&a<=0xcffcu);for(U i=0;i<4u;++i)bytes[a-0x1000u+i]=static_cast<unsigned char>(v>>((3u-i)*8u));}
    void WriteHalf(U a,U v){Check(a>=0x1000u&&a<=0xcffeu);bytes[a-0x1000u]=static_cast<unsigned char>(v>>8);bytes[a-0x1000u+1u]=static_cast<unsigned char>(v);}
    void MoveVmArenaBytes(U d,U s,U n){Check(d>=0x1000u&&s>=0x1000u&&d<=0xd000u&&s<=0xd000u&&n<=0xd000u-d&&n<=0xd000u-s);std::vector<unsigned char> tmp;for(U i=0;i<n;++i)tmp.push_back(ReadByte(s+i));for(U i=0;i<n;++i)bytes[d-0x1000u+i]=tmp[i];}
    U ResolveVmPoolManager(){return 0x2000u;}
    void LockVmHeap(U a,U t){if(a==0x20f4u){Check(!small_lock&&(t==0u||t==0xffffffffu));++small_lock;++sweeps;}else if(a==0x102cu){Check(!lock44&&(t==0xffffffffu||(t==0u&&lock72)));++lock44;}else{Check(a==0x1048u&&t==0xffffffffu&&!lock72);++lock72;}}
    void UnlockVmHeap(U a){if(a==0x20f4u){Check(small_lock==1u);--small_lock;}else if(a==0x102cu){Check(lock44==1u);--lock44;}else{Check(a==0x1048u&&lock72==1u);--lock72;}}
  } ops;
  const auto check=Ops::Check;
  constexpr U h=0x1000u,a=h+4u,m=0x2000u,start=0x4000u,end=0xd000u;
  OriginalVmHeapArenaBackend<Ops,true,true> heap(ops,h);
  InitializeOriginalVmArena(a,start,end-start,ops);
  ops.WriteWord(h+108u,64u);ops.WriteWord(h+120u,end);
  const U metadata=heap.AllocateVmRaw(4096u,4u,0u,0u);
  const U p1=heap.AllocateVmRaw(4096u,4u,0u,0u),p2=heap.AllocateVmRaw(4096u,4u,0u,0u);
  check(metadata&&p1&&p2&&ops.ReadWord(h+104u)==3u);
  constexpr U cap=4088u/28u;
  const U r1=metadata+4096u-cap*28u,r2=r1+28u;
  // Populate actual allocated page with 28-byte metadata slots. Two
  // records live; all other slots belong to its free chain.
  ops.WriteWord(m+228u,metadata);ops.WriteWord(m+232u,28u);ops.WriteWord(m+236u,2u);
  ops.WriteWord(metadata,0u);ops.WriteWord(metadata+4u,0u);
  for(U i=2;i<cap;++i){const U p=r1+i*28u;ops.WriteWord(p,i+1u<cap?p+28u:0u);}
  ops.WriteWord(m+224u,r1+56u);ops.WriteWord(m, r1);ops.WriteWord(m+220u,2u);
  ops.WriteWord(r1,128u);ops.WriteWord(r1+4u,r2);ops.WriteWord(r2,128u);ops.WriteWord(r2+4u,0u);
  const auto populate=[&](U r,U page,U live){
    constexpr U stride=128u,n=4088u/stride;
    const U first=page+4096u-n*stride;
    ops.WriteWord(r+8u,first+live*stride);ops.WriteWord(r+12u,page);ops.WriteWord(r+16u,stride);ops.WriteWord(r+20u,live);
    ops.WriteWord(page,0u);ops.WriteWord(page+4u,0u);
    for(U i=live;i<n;++i)ops.WriteWord(first+i*stride,i+1u<n?first+(i+1u)*stride:0u);
    return first;
  };
  populate(r1,p1,0u);const U live=populate(r2,p2,1u);
  ops.WriteWord(live,0x12345678u);
  heap.ReclaimHeap(h,0u,1u); // trim but no page-range shrink
  check(ops.ReadWord(m)==r2&&ops.ReadWord(m+220u)==1u&&ops.ReadWord(m+236u)==1u);
  check(ops.ReadWord(h+112u)==p1&&ops.ReadWord(live)==0x12345678u);
  ops.WriteWord(live,ops.ReadWord(r2+8u));ops.WriteWord(r2+8u,live);ops.WriteWord(r2+20u,0u);
  heap.ReclaimHeap(h,1u,1u);
  check(!ops.ReadWord(m)&&!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u));
  check(!ops.ReadWord(m+224u)&&!ops.ReadWord(m+228u));
  check(!ops.ReadWord(h+104u)&&!ops.ReadWord(h+112u)&&!ops.lock44&&!ops.lock72&&!ops.small_lock&&ops.sweeps==2u);
  check(OriginalVmFreeTailEnd(a,ops)==end-64u-8u);
  check(heap.AllocateVmRaw(4096u,4u,0u,0u)==metadata);
  heap.ReleaseVmRawAllocation(metadata);
  check(!ops.lock44&&!ops.lock72&&!ops.small_lock);
}
