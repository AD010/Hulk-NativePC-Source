#pragma once
#include "eor_original_vm_reference_conversion.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmReferenceConversion(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;U allocation=0;
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){WriteWord(a,v&255u);}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocation;}
    void CallVmOwnedRelease(U f,U p){if(m.at(0x82ed3130u)||m.at(0x82ed2ea0u)||m.at(0x2010u)!=p)std::abort();calls.insert(calls.end(),{f,p});}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U source=0x1000u,p=0x2000u;
  ops.m={{0x82ed29f8u,0u},{0x82ed29c4u,0u},{0x82ed2ea0u,0u},{0x82ed3130u,0u}};
  // Missing source storage deliberately ensures failure never reads it.
  for(U tag:{98u,100u,105u,114u}){
    ops.calls.clear();check(!ConvertOriginalVmReferenceNumeric(source,tag,ops));
    const U n=tag==100u?24u:tag==114u?20u:16u;check((ops.calls==std::vector<U>{n,n}));
  }
  check(!ops.m.count(p)&&!ops.m.count(source+12u));
  ops.allocation=p;
  for(U word:{0u,1u,0xffffffffu,0x80000000u}){
    ops.m[source+12u]=word;
    check(ConvertOriginalVmReferenceNumeric(source,'b',ops)==p&&ops.ReadWord(p+12u)==(word!=0u));
    DestroyOriginalVmScalarValue(p,true,ops);
    check(ConvertOriginalVmReferenceNumeric(source,'i',ops)==p&&ops.ReadWord(p+12u)==word);
    DestroyOriginalVmScalarValue(p,false,ops);
    check(ConvertOriginalVmReferenceNumeric(source,'r',ops)==p&&ops.ReadWord(p+12u)==word&&!ops.ReadWord(p+16u));
    DestroyOriginalVmReferenceValue(p,ops);
    check(ConvertOriginalVmReferenceNumeric(source,'d',ops)==p&&ops.ReadWord(p+12u)==word&&!ops.ReadWord(p+16u)&&!ops.ReadWord(p+20u));
    check(ops.ReadWord(0x82ed3130u)==1u&&ops.ReadWord(0x82ed2ea0u)==1u);
    ops.m[p+16u]=0x4000u;ops.m[0x4000u]=0x5000u;ops.m[0x5000u]=0x12345678u;ops.calls.clear();
    DestroyOriginalVmDerivedReference(p,ops);check((ops.calls==std::vector<U>{0x12345678u,0x4000u}));
    check(ops.ReadWord(p)==0x82001288u&&!ops.ReadWord(p+16u)&&!ops.ReadWord(0x82ed3130u)&&!ops.ReadWord(0x82ed2ea0u));
  }
  check(!ops.ReadWord(0x82ed29f8u)&&!ops.ReadWord(0x82ed29c4u));
}
