#pragma once
#include "eor_original_vm_vector_value.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmVectorValue(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;U allocation=0;
    U ReadWord(U p){return m.at(p);}
    void WriteWord(U p,U v){m[p]=v;}
    void WriteByte(U p,U v){WriteWord(p,v&255u);}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocation;}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x2000u,source=0x1000u;
  ops.m={{0x82ed2e38u,0u},{0x82ed3de4u,0u},{0x82ed29f8u,0u},{0x82ed29c4u,0u},{source+12u,0xbe000000u}};
  for(U tag:{98u,105u,118u,119u}){
    check(!ConvertOriginalVmFloatNumeric<true>(source,tag,ops));
    check(!ops.m.count(12u)&&!ops.m.count(16u)&&!ops.m.count(20u)&&!ops.m.count(24u)&&!ops.m.count(28u));
  }
  ops.allocation=p;
  for(bool four:{false,true}){
    ops.m[p+12u]=0xdeadbeefu;
    check(ConvertOriginalVmFloatNumeric<true>(source,four?'w':'v',ops)==p);
    check(ops.ReadWord(p+12u)==(four?0xdeadbeefu:0xbe000000u));
    for(U i=four?16u:12u;i<(four?32u:24u);i+=4u)check(ops.ReadWord(p+i)==0xbe000000u);
    DestroyOriginalVmVectorValue(p,four,ops);
    check(ops.ReadWord(p)==0x82001288u&&!ops.ReadWord(0x82ed2e38u)&&!ops.ReadWord(0x82ed3de4u));
  }
  for(const auto& [bits,result]:std::map<U,U>{{0u,0u},{0x80000000u,0u},{0x3fc00000u,1u},{0xbfc00000u,0xffffffffu},{0x4effffffu,0x7fffff80u},{0x4f000000u,0x7fffffffu},{0xcf000001u,0x80000000u},{0x7f800000u,0x7fffffffu},{0xff800000u,0x80000000u},{0x7fc12345u,0x80000000u}})check(OriginalVmTruncateFloat(bits)==result);
}
