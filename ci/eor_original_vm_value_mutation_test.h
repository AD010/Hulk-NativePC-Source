#pragma once
#include "eor_original_vm_value_mutation.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmValueMutation() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::map<U,U> m;
    std::vector<U> trace;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){return m.at(a);}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){m.at(a)=v&255u;}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    void CallVmValueObserver(U f,U n,U v){trace.insert(trace.end(),{1,f,n,v,ReadByte(v+12u)});WriteWord(n+4u,0u);}
    U CallVmType(U f,U n){trace.insert(trace.end(),{2,f,n});return ReadWord(n+16u);}
    void ReleaseVmStringPool(U p,U n,U b){trace.insert(trace.end(),{3,p,n,b});}
    void ReleaseVmStringHeap(U p){trace.insert(trace.end(),{4,p});}
    void ReleaseVmValue(U p,U n,U b){trace.insert(trace.end(),{5,p,n,b});}
    void ReleaseVmRawAllocation(U p){trace.insert(trace.end(),{6,p});}
    void LockVmHeap(U p,U n){trace.insert(trace.end(),{7,p,n});}
    void UnlockVmHeap(U p){trace.insert(trace.end(),{8,p});}
    void ReleaseVmArenaAllocation(U p,U a){trace.insert(trace.end(),{9,p,a});}
  } ops;
  const auto check=Ops::Check;
  for(U base:{0x1000u,0x2000u,0x3000u,0x4000u,0x5000u,0x6000u,0x7000u})
    for(U i=0;i<256u;++i)ops.m[base+i]=0u;
  for(U i=0;i<4u;++i)ops.m[0x82ed3614u+i]=0u;
  ops.m[0x82ed2ac0u]=1u;
  const char yes[]="true",no[]="false",upper[]="TrUE";
  for(U i=0;i<sizeof(yes);++i)ops.m[0x82000654u+i]=static_cast<U>(yes[i]);
  for(U i=0;i<sizeof(no);++i)ops.m[0x820474f4u+i]=static_cast<U>(no[i]);
  for(U i=0;i<sizeof(upper);++i)ops.WriteByte(0x3000u+i,static_cast<U>(upper[i]));
  constexpr U a=0x1000u,b=0x2000u,text=0x3000u,node=0x4000u,next=0x4020u,vt=0x5000u,heap=0x7000u;
  ops.WriteWord(a+8u,node);ops.WriteWord(node,vt);ops.WriteWord(next,vt);ops.WriteWord(node+4u,next);ops.WriteWord(vt+8u,0xabcdef00u);
  ops.WriteByte(a+12u,1u);
  check(ParseOriginalVmByteValue(a,text,ops));
  check((ops.trace==std::vector<U>{1,0xabcdef00u,node,a,1,1,0xabcdef00u,next,a,1}));
  check(ops.ReadWord(node+4u)==0u);
  ops.trace.clear();ops.WriteByte(text+4u,'!');ops.WriteByte(text+5u,0u);
  check(!ParseOriginalVmByteValue(a,text,ops)&&ops.trace.empty()&&ops.ReadByte(a+12u)==1u);
  check(CompareOriginalVmAscii(0x82000654u,0x820474f4u,ops)==14);
  ops.WriteWord(a,vt);ops.WriteWord(b,vt);ops.WriteWord(vt+44u,0x1234u);ops.WriteWord(a+16u,0x164u);ops.WriteWord(b+16u,0x64u);ops.WriteByte(b+12u,1u);
  check(EqualOriginalVmByteValue(a,b,ops));
  check((ops.trace==std::vector<U>{2,0x1234u,b,2,0x1234u,a}));
  ops.trace.clear();ops.WriteWord(b+16u,0x65u);check(!EqualOriginalVmByteValue(a,b,ops));
  ops.trace.clear();ops.WriteWord(a+12u,0x6002u);ops.WriteHalf(0x6000u,128u);
  check(DeleteOriginalVmStringValue(a,2u,ops)==a);
  check((ops.trace==std::vector<U>{3,0x6000u,128,22}));
  check(ops.ReadWord(a)==0x82001288u&&ops.ReadWord(a+12u)==kOriginalEmptyString&&ops.ReadWord(0x82ed3614u)==0xffffffffu);
  ops.trace.clear();ops.WriteWord(b+12u,0x6001u);check(DeleteOriginalVmStringValue(b,1u,ops)==b);
  check((ops.trace==std::vector<U>{4,0x6001u,5,b,16,16}));
  ops.trace.clear();ReleaseOriginalVmHeapToken(heap,0u,ops);check(ops.trace.empty());
  ReleaseOriginalVmHeapToken(heap,0x6001u,ops);check((ops.trace==std::vector<U>{6,0x6000u}));
  ops.trace.clear();ops.WriteWord(node,0x6000u);ops.WriteHalf(node+8u,9u);ops.WriteWord(heap+196u,next);ops.WriteWord(heap+228u,1u);
  ReleaseOriginalVmHeapToken(heap,node,ops);
  check((ops.trace==std::vector<U>{7,heap+44u,0xffffffffu,9,heap+4u,0x6000u,8,heap+44u}));
  check(ops.ReadHalf(node+8u)==0u&&ops.ReadWord(node)==next&&ops.ReadWord(heap+196u)==node&&ops.ReadWord(heap+228u)==0u);
}
