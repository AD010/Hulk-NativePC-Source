#pragma once
#include "eor_original_vm_typed_values.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmTypedValues() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::map<U,U> m;
    std::vector<U> trace;
    U alloc=0;
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U v){m.at(a)=v;trace.insert(trace.end(),{1,a,v});}
    void WriteByte(U a,U v){auto& w=m.at(a&~3u);const U shift=(3u-(a&3u))*8u;w=(w&~(255u<<shift))|((v&255u)<<shift);trace.insert(trace.end(),{2,a,v&255u});}
    U AllocateVmValue(U a,U b){trace.insert(trace.end(),{3,a,b});return alloc;}
  } ops;
  const auto check=[](bool ok){if(!ok)std::abort();};
  constexpr U p=0x1000u,word_count=0x82ed29c4u,byte_count=0x82ed29f8u;
  ops.m={{p,0u},{p+4u,0u},{p+8u,0xffffffffu},{p+12u,0xdeadbeefu},{word_count,0xffffffffu},{byte_count,0xffffffffu}};
  check(InitializeOriginalVmScalarValue(p,false,ops)==p);
  check((ops.trace==std::vector<U>{1,p+8u,0,1,p,0x820725a8u,1,p+4u,1,1,p,0x82000498u,1,word_count,0,1,p+12u,0}));
  DestroyOriginalVmScalarValue(p,false,ops);
  check(ops.m.at(p)==0x82001288u && ops.m.at(word_count)==0xffffffffu);
  ops.trace.clear();ops.m.at(p+12u)=0xdeadbeefu;
  check(CreateOriginalVmByteValue(ops)==0u);
  check((ops.trace==std::vector<U>{3,16,16}));
  ops.trace.clear();ops.alloc=p;
  check(CreateOriginalVmByteValue(ops)==p);
  check((ops.trace==std::vector<U>{3,16,16,1,p+8u,0,1,p,0x820725a8u,1,p+4u,1,1,p,0x82000500u,1,byte_count,0,2,p+12u,0}));
  check(ops.m.at(p+12u)==0x00adbeefu);
  DestroyOriginalVmScalarValue(p,true,ops);
  check(ops.m.at(p)==0x82001288u && ops.m.at(byte_count)==0xffffffffu && ops.m.at(p+12u)==0x00adbeefu);
  ops.trace.clear();check(ConstructOriginalVmByteValue(0u,ops)==0u && ops.trace.empty());
  check(ConstructOriginalVmByteValue(p,ops)==p && ops.trace.front()==1u);
  check(ops.m.at(byte_count)==0u);
}
