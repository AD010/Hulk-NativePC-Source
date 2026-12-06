#pragma once
#include "eor_original_vm_arena_search.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <stdexcept>

inline void TestOriginalVmArenaSearch() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U raw=0,carve=1;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadByte(U a){return m.at(a);}
    U ReadWord(U a){U v=0;for(U i=0;i<4;++i)v=(v<<8)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){m.at(a)=v&255u;}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    U CarveVmArenaBlock(U a,U p,U n,U node,U meta){trace.insert(trace.end(),{1,a,p,n,node,meta});return carve?p:0u;}
    U AllocateVmRaw(U n,U align,U meta,U extra){trace.insert(trace.end(),{2,n,align,meta,extra});return raw;}
    void LockVmHeap(U a,U timeout){trace.insert(trace.end(),{3,a,timeout});}
    void UnlockVmHeap(U a){trace.insert(trace.end(),{4,a});}
    void ReleaseVmDescriptorPool(U a,U n,U b){trace.insert(trace.end(),{5,a,n,b});}
  } ops;
  const auto check=Ops::Check;
  constexpr U manager=0x1000u,arena=manager+4u,scratch=0x2000u,descriptor=0x3000u,node=0x4004u,next=0x5000u;
  for(U start:{manager,scratch,descriptor,node,next})for(U i=0;i<256u;++i)ops.m[start+i]=0u;
  ops.m[0x82ed2ac0u]=1u;
  ops.WriteByte(manager,1u);ops.WriteWord(arena,node);ops.WriteWord(arena+4u,next);ops.WriteWord(arena+16u,0xffffffffu);
  ops.WriteWord(node+4u,0x80000040u);ops.WriteWord(node+12u,next);
  ops.WriteWord(next+4u,128u);ops.WriteWord(next+8u,node);
  MeasureOriginalVmArena(arena,scratch,scratch+4u,ops);
  check(ops.ReadWord(scratch)==192u && ops.ReadWord(scratch+4u)==128u);
  check(SearchOriginalVmArena(arena,8u,16u,17u,99u,false,ops)==0x4010u);
  check(SearchOriginalVmArena(arena,8u,16u,17u,99u,true,ops)==0x5070u);
  check((ops.trace==std::vector<U>{1,arena,0x4010u,8,node,17,1,arena,0x5070u,8,next,17}));
  ops.trace.clear();check(!SearchOriginalVmArena(arena,129u,4u,0u,0u,false,ops));
  check(ops.ReadWord(arena+16u)==132u&&ops.trace.empty());
  check(!SearchOriginalVmArena(arena,132u,4u,0u,0u,false,ops)&&ops.trace.empty());
  ops.WriteWord(arena+16u,0xffffffffu);ops.WriteWord(manager+196u,descriptor);ops.WriteWord(descriptor,0x3010u);ops.WriteWord(manager+228u,0xffffffffu);
  check(AllocateOriginalVmHeapToken(manager,0x12345678u,0xdeadbeefu,8u,16u,17u,99u,scratch,ops)==descriptor);
  check(ops.ReadWord(descriptor)==0x4010u && ops.ReadWord(descriptor+4u)==0xdeadbeefu && ops.ReadWord(descriptor+8u)==0x00105678u);
  check(ops.ReadWord(manager+196u)==0x3010u&&ops.ReadWord(manager+192u)==descriptor&&ops.ReadWord(manager+228u)==0u);
  check((ops.trace==std::vector<U>{3,manager+44u,0xffffffffu,1,arena,0x4010u,8,node,17,4,manager+44u}));
  ops.trace.clear();ops.raw=0x9000u;
  check(AllocateOriginalVmHeapToken(manager,0u,0u,4096u,4u,17u,99u,scratch,ops)==0x9001u);
  check((ops.trace==std::vector<U>{2,4096,4,17,99}));
  ops.trace.clear();ops.raw=0;
  check(!AllocateOriginalVmHeapToken(manager,0u,0u,4096u,4u,17u,99u,scratch,ops));
  check(ops.ReadWord(scratch)==192u&&ops.ReadWord(scratch+4u)==128u);
  ops.trace.clear();ops.WriteWord(manager+196u,descriptor);ops.WriteWord(descriptor,0x3010u);
  check(!AllocateOriginalVmHeapToken(manager,0u,0u,4097u,4u,17u,99u,scratch,ops));
  check(ops.ReadWord(manager+196u)==descriptor&&ops.ReadWord(descriptor)==0x3010u);
  check(ops.ReadWord(scratch)==128u&&ops.ReadWord(scratch+4u)==192u);
  check((ops.trace==std::vector<U>{3,manager+44u,0xffffffffu,4,manager+44u,5,descriptor,12,12}));
  ops.trace.clear();ops.WriteWord(manager+196u,0u);ops.WriteWord(arena+16u,0xffffffffu);
  bool fault=false;try{(void)AllocateOriginalVmHeapToken(manager,0u,0u,8u,4u,0u,0u,scratch,ops);}catch(const std::out_of_range&){fault=true;}
  check(fault&&ops.ReadWord(manager+228u)==1u);
}
