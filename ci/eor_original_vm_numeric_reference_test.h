#pragma once
#include "eor_original_vm_numeric_reference.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmNumericReference(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;
    std::vector<U> calls;
    U allocation=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){WriteWord(a,v&255u);}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocation;}
    void CallVmOwnedRelease(U f,U p){calls.insert(calls.end(),{f,p});if(m.at(0x82ed2ea0u)!=0u||m.at(0x2010u)!=p)std::abort();}
    void CallVmStringFormatter(U,U,U,U){std::abort();}
    void AssignVmStringStorage(U,U,U){std::abort();}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U source=0x1000u,p=0x2000u,scratch=0x3000u;
  ops.m={{0x82ed2990u,0u},{0x82ed2ea0u,0u},{0x82ed29f8u,0u},{source+12u,0xffffffffu}};
  for(U type:{98u,102u,114u}){
    ops.calls.clear();check(!ConvertOriginalVmIntegerValue<true>(source,type,scratch,ops));
    check(!ops.m.count(12u)&&!ops.m.count(p)&&ops.calls==(type==114u?std::vector<U>{20u,20u}:std::vector<U>{16u,16u}));
  }
  ops.allocation=p;
  check(ConvertOriginalVmIntegerValue(source,'f',scratch,ops)==p&&ops.ReadWord(p+12u)==0xbf800000u);
  DestroyOriginalVmFloatValue(p,ops);check(!ops.ReadWord(0x82ed2990u)&&ops.ReadWord(p)==0x82001288u);
  check(ConvertOriginalVmIntegerValue(source,'r',scratch,ops)==p&&ops.ReadWord(p+12u)==0xffffffffu&&!ops.ReadWord(p+16u));
  ops.m[p+16u]=0x4000u;ops.m[0x4000u]=0x5000u;ops.m[0x5000u]=0x12345678u;ops.calls.clear();
  DestroyOriginalVmReferenceValue(p,ops);
  check((ops.calls==std::vector<U>{0x12345678u,0x4000u})&&!ops.ReadWord(p+16u)&&ops.ReadWord(p)==0x82001288u);
  check(ops.ReadWord(p+12u)==0xffffffffu&&!ops.ReadWord(0x82ed2ea0u));
}
