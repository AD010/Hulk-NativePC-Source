#pragma once
#include "eor_original_vm_heap_backend.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmPageRange() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::array<unsigned char,0x8000> bytes{};
    U count=0,lock44=0,lock72=0,sweeps=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){if(a==0x82ed2ac0u)return 1u;Check(a>=0x1000u&&a<0x9000u);return bytes[a-0x1000u];}
    U ReadWord(U a){if(a==0x82ed31b8u)return count;U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteWord(U a,U v){if(a==0x82ed31b8u){count=v;return;}Check(a>=0x1000u&&a<=0x8ffcu);for(U i=0;i<4u;++i)bytes[a-0x1000u+i]=static_cast<unsigned char>(v>>((3u-i)*8u));}
    void WriteHalf(U a,U v){Check(a>=0x1000u&&a<=0x8ffeu);bytes[a-0x1000u]=static_cast<unsigned char>(v>>8);bytes[a-0x1000u+1u]=static_cast<unsigned char>(v);}
    void MoveVmArenaBytes(U d,U s,U n){Check(d>=0x1000u&&s>=0x1000u&&d<=0x9000u&&s<=0x9000u&&n<=0x9000u-d&&n<=0x9000u-s);std::vector<unsigned char> tmp;for(U i=0;i<n;++i)tmp.push_back(ReadByte(s+i));for(U i=0;i<n;++i)bytes[d-0x1000u+i]=tmp[i];}
    void LockVmHeap(U a,U t){if(a==0x102cu){Check(!lock44&&(t==0xffffffffu||(t==0u&&lock72)));++lock44;}else{Check(a==0x1048u&&t==0xffffffffu&&!lock72);++lock72;}}
    void UnlockVmHeap(U a){if(a==0x102cu){Check(lock44==1u);--lock44;}else{Check(a==0x1048u&&lock72==1u);--lock72;}}
    void SweepVmSmallPool(U h,U p){Check(h==0x1000u&&p==1u&&!lock44&&!lock72);++sweeps;}
    void ReleaseVmDescriptorPool(U,U,U){std::abort();}
  };
  const auto check=Ops::Check;
  constexpr U h=0x1000u,a=h+4u,start=0x4000u,end=0x9000u;
  for(U trial=0;trial<4u;++trial){
    Ops ops;OriginalVmHeapArenaBackend<Ops,true> heap(ops,h);
    InitializeOriginalVmArena(a,start,end-start,ops);
    ops.WriteWord(h+108u,64u);ops.WriteWord(h+120u,end);
    const U first=heap.AllocateVmRaw(4096u,4u,0u,0u);
    check(first==end-4096u-64u&&ops.ReadWord(h+104u)==1u&&!ops.lock44&&!ops.lock72);
    const U second=heap.AllocateVmRaw(4096u,4u,0u,0u),third=heap.AllocateVmRaw(4096u,4u,0u,0u);
    check(second==first-4096u&&third==second-4096u&&ops.ReadWord(h+104u)==3u);
    // Impossible explicit growth restores the former allocated page range.
    check(!InitializeOriginalVmHeapPageRange(h,6u,ops));
    check(ops.ReadWord(h+104u)==3u&&ops.ReadWord(h+116u)==third);
    if(trial>=1u)heap.ReleaseVmRawAllocation(third);
    if(trial>=2u)heap.ReleaseVmRawAllocation(second);
    if(trial>=3u)heap.ReleaseVmRawAllocation(first);
    heap.ReclaimHeap(h,0x100u,1u);check(ops.ReadWord(h+104u)==3u&&ops.sweeps==1u);
    heap.ReclaimHeap(h,1u,1u);
    check(ops.ReadWord(h+104u)==3u-trial&&ops.ReadWord(h+116u)==third+4096u*trial);
    check(ops.ReadWord(h+100u)==3u*4096u+64u&&ops.sweeps==2u&&!ops.lock44&&!ops.lock72);
    check(OriginalVmFreeTailEnd(a,ops)==ops.ReadWord(h+116u)-8u);
    check(ops.ReadWord(a)==ops.ReadWord(a+4u)&&ops.ReadWord(a)==ops.ReadWord(a+8u));
    if(trial){const U page=heap.AllocateVmRaw(4096u,4u,0u,0u);check(page==third+4096u*(trial-1u));heap.ReleaseVmRawAllocation(page);}
    check(!ops.lock44&&!ops.lock72);
  }
}
