#pragma once
#include "eor_original_vm_heap_backend.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmHeapArenaBackend() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::array<unsigned char,0x9000> bytes{};
    U count=0,lock44=0,lock72=0,callbacks=0,prepared=0,finished=0,reclaims=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){if(a==0x82ed2ac0u)return 1u;Check(a>=0x1000u&&a<0xa000u);return bytes[a-0x1000u];}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){if(a==0x82ed31b8u)return count;if(a==0x82ed2accu)return 0x12345678u;return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){Check(a>=0x1000u&&a<0xa000u);bytes[a-0x1000u]=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){if(a==0x82ed31b8u){count=v;return;}WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    void MoveVmArenaBytes(U d,U s,U n){Check(d>=0x1000u&&d<=0xa000u&&s>=0x1000u&&s<=0xa000u&&n<=0xa000u-d&&n<=0xa000u-s);std::vector<unsigned char> copy;for(U i=0;i<n;++i)copy.push_back(bytes[s-0x1000u+i]);for(U i=0;i<n;++i)bytes[d-0x1000u+i]=copy[i];}
    void LockVmHeap(U a,U t){if(a==0x102cu){Check(!lock44&&(t==0xffffffffu||(t==0u&&lock72)));++lock44;}else{Check(a==0x1048u&&t==0xffffffffu&&!lock72);++lock72;}}
    void UnlockVmHeap(U a){if(a==0x102cu){Check(lock44==1u);--lock44;}else{Check(a==0x1048u&&lock72==1u);--lock72;}}
    U InitializeHeapPageRange(U,U){std::abort();}
    void ReclaimHeap(U h,U a,U b){Check(h==0x1000u&&a==1u&&b==1u&&!lock44&&!lock72);++reclaims;}
    void ReleaseVmDescriptorPool(U,U,U){std::abort();}
    void PrepareVmHeapRelocations(U h){Check(h==0x1000u&&lock44==1u);++prepared;}
    void FinishVmHeapRelocations(U h){Check(h==0x1000u&&!lock44&&!lock72);++finished;}
    void CallVmRelocationFinalizer(U f){Check(f==0x87654321u&&!lock44&&!lock72);++finished;}
    void CallVmRelocation(U f,U d){Check(f==0x12345678u&&lock44==1u&&ReadHalf(d+10u)==1u&&ReadWord(d)<0x9000u);++callbacks;}
  };
  const auto check=Ops::Check;
  constexpr U h=0x1000u,a=h+4u,scratch=0x2000u,descriptors=0x3100u;
  for(bool recovered:{false,true}){
  Ops ops;
  OriginalVmHeapArenaBackend<Ops> heap(ops,h);
  InitializeOriginalVmArena(a,0x4000u,0x6000u,ops);
  const U first=SearchOriginalVmArena(a,4096u,4u,0u,0u,true,heap);check(first!=0u);
  ops.WriteWord(h+116u,first);ops.WriteWord(h+100u,4096u);ops.WriteWord(h+104u,1u);ops.WriteByte(h,1u);
  ops.WriteWord(h+196u,descriptors);for(U i=0;i<16u;++i)ops.WriteWord(descriptors+12u*i,i<15u?descriptors+12u*(i+1u):0u);
  const U page1=heap.Allocate(h,0u,0u,4096u,4u,0u,0u,scratch);check(page1==((first-4096u)|1u));
  const U page2=heap.Allocate(h,0u,0u,4096u,4u,0u,0u,scratch);check(page2==((first-8192u)|1u));
  check(ops.ReadWord(h+104u)==3u&&ops.ReadWord(h+100u)==12288u&&!ops.lock44&&!ops.lock72);
  heap.Release(h,page1);check(heap.Allocate(h,0u,0u,4096u,4u,0u,0u,scratch)==page1);heap.Release(h,page2);heap.Release(h,page1);
  ops.WriteByte(h,0u);const U raw=heap.Allocate(h,0u,0u,80u,16u,0u,0u,scratch);
  check((raw&1u)&&((raw&~1u)&15u)==0u);heap.Release(h,raw);ops.WriteByte(h,1u);
  std::array<U,8> tokens{},original{};
  for(U i=0;i<8u;++i){const U d=heap.Allocate(h,1u,i,64u,16u,0u,0u,scratch);check(d&&!(d&1u));tokens[i]=d;original[i]=ops.ReadWord(d);for(U j=0;j<64u;++j)ops.WriteByte(original[i]+j,i*64u+j);}
  for(U i=0;i<8u;i+=2u)heap.Release(h,tokens[i]);
  for(U i=0;i<4u;++i)ops.WriteWord(0x3000u+4u*i,tokens[2u*i+1u]);
  ops.WriteWord(h+188u,0x3000u);
  if(recovered){
    ops.WriteWord(h+184u,descriptors);ops.WriteWord(h+232u,0x3200u);
    ops.WriteWord(0x3200u,0x87654321u);ops.WriteWord(0x3208u,0u);
    CompactOriginalVmHeap<true>(h,ops);
  }else CompactOriginalVmHeap(h,ops);
  check(ops.prepared==(recovered?0u:1u)&&ops.finished==1u&&ops.callbacks==4u);
  for(U i=1;i<8u;i+=2u){const U p=ops.ReadWord(tokens[i]);check(p<original[i]&&(p&15u)==0u);for(U j=0;j<64u;++j)check(ops.ReadByte(p+j)==((i*64u+j)&255u));heap.Release(h,tokens[i]);}
  check(ops.ReadWord(h+228u)==0u&&!ops.lock44&&!ops.lock72);
  check(heap.AllocateVmRaw(0x7ffffff0u,4u,0u,0u)==0u&&ops.reclaims==1u);
  check(ops.ReadWord(a)==ops.ReadWord(a+4u)&&ops.ReadWord(a)==ops.ReadWord(a+8u));
  }
}
