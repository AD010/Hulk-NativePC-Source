#pragma once
#include "eor_original_vm_heap_backend.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmPoolLifecycle(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::array<unsigned char,0xc000> bytes{};
    U count=0,lock44=0,lock72=0,small_lock=0,sweeps=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){if(a==0x82ed2ac0u)return 1u;Check(a>=0x1000u&&a<0xd000u);return bytes[a-0x1000u];}
    U ReadWord(U a){if(a==0x82ed31b8u)return count;U v=0;for(U i=0;i<4u;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){Check(a>=0x1000u&&a<0xd000u);bytes[a-0x1000u]=static_cast<unsigned char>(v);}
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
  // Only initialize manager fields, not slab/record lists.
  ops.WriteWord(m+216u,0xffffffffu);ops.WriteWord(m+232u,28u);
  const U p1=heap.AcquireSmallPool(128u,7u),p2=heap.AcquireSmallPool(128u,9u);
  check(p1&&p2&&p2==p1+128u&&ops.ReadWord(m+220u)==1u&&ops.ReadWord(m+236u)==1u);
  check(ops.ReadWord(m+7u*4u)==ops.ReadWord(m+212u)&&!ops.ReadWord(m+9u*4u));
  const U p3=heap.AcquireSmallPool(28u,28u),large=heap.AcquireSmallPool(2045u,31u);
  check(p3&&large&&ops.ReadWord(m+220u)==3u&&ops.ReadWord(m+236u)==3u);
  ops.WriteWord(p2,0x12345678u);ops.WriteWord(p3,0xdeadbeefu);
  heap.ReleaseSmallPool(p1,128u,7u);
  check(heap.AcquireSmallPool(128u,7u)==p1);
  heap.ReleaseSmallPool(p1,128u,7u);heap.ReleaseSmallPool(large,2045u,31u);
  heap.ReclaimHeap(h,0u,1u);
  check(ops.ReadWord(m+220u)==2u&&ops.ReadWord(m+236u)==2u);
  check(ops.ReadWord(p2)==0x12345678u&&ops.ReadWord(p3)==0xdeadbeefu);
  heap.ReleaseSmallPool(p2,128u,7u);heap.ReleaseSmallPool(p3,28u,28u);
  heap.ReclaimHeap(h,1u,1u);
  check(!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u)&&!ops.ReadWord(m+224u)&&!ops.ReadWord(m+228u));
  check(!ops.ReadWord(h+104u)&&!ops.ReadWord(h+112u)&&!ops.lock44&&!ops.lock72&&!ops.small_lock);
  check(OriginalVmFreeTailEnd(a,ops)==end-64u-8u);
  const U again=heap.AcquireSmallPool(128u,7u);check(again==p1);
  heap.ReleaseSmallPool(again,128u,7u);heap.ReclaimHeap(h,1u,1u);
  check(!ops.ReadWord(m+220u)&&!ops.ReadWord(h+104u)&&!ops.lock44&&!ops.lock72&&!ops.small_lock);
}
