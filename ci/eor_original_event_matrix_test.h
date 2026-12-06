#pragma once
#include "eor_original_event_dispatch.h"
#include "eor_original_shader_matrices.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalEventMatrices() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U calls=0;
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U v){m[a]=v;}
    U FindResourceMethod(U a,U k){trace.insert(trace.end(),{2,a,k});m.at(0x3000)=9u;return calls++?0x8100u:0u;}
    U CallEventClassVirtual(U f,U a){trace.insert(trace.end(),{3,f,a});return 0x6000u;}
    U FindClassMethod(U a,U k){trace.insert(trace.end(),{4,a,k});return 0x8200u;}
    U GetEventInterpreter(U a){trace.insert(trace.end(),{5,a});return 0x9000u;}
    U ExecuteEventMethod(U a,U b,U c){trace.insert(trace.end(),{6,a,b,c});return 0u;}
    void ReleaseEventResult(U a){trace.insert(trace.end(),{7,a});}
  } ops;
  constexpr U owner=0x2000u,event=0x3000u;
  ops.m={{owner,0x4000u},{owner+16u,0u},{owner+124u,0x5000u},{event,5u},
    {event+20u,0u},{0x4008u,0xb000u},{0x5018u,7u},{0x6028u,0x7000u}};
  check(NotifyOriginalEvent(owner,event,ops)==1u && ops.m.at(event+20u)==owner);
  check((ops.trace==std::vector<U>{2,0x5000u,~(7u^5u),2,0x5000u,9u,
      5,0x810cu,6,0x9000u,0x810cu,event,7,0}));
  ops.m[owner+16u]=0x20000000u;ops.trace.clear();check(NotifyOriginalEvent(owner,event,ops)==0u && ops.trace.empty());
  ops.m[owner+124u]=0u;ops.trace.clear();check(QueryOriginalEvent(owner,event,ops)==0u);
  check((ops.trace==std::vector<U>{3,0xb000u,owner,4,0x7000u,9u,5,0x820cu,6,0x9000u,0x820cu,event}));
  ops.m[owner+124u]=0x5000u;ops.calls=0;ops.trace.clear();
  check(FindOriginalEventSymbolMethod(owner,5u,ops)==0x810cu);
  check((ops.trace==std::vector<U>{2,0x5000u,~(7u^5u),2,0x5000u,5u}));
  constexpr U matrix=0x10000u;
  for(U i=0;i<48u;++i)ops.m[matrix+4u*i]=i;
  CopyOriginalShaderMatrix(matrix,matrix,true,ops);
  for(U i=0;i<16u;++i)check(ops.m.at(matrix+4u*i)==(i%4u)*4u+i/4u);
  CopyOriginalShaderMatrix(matrix+4u,matrix,false,ops);
  for(U i=0;i<16u;++i)check(ops.m.at(matrix+4u+4u*i)==(i%4u)*4u+i/4u);
  for(U i=0;i<48u;++i)ops.m[matrix+4u*i]=i;
  ops.m[owner+8u]=matrix;
  WriteOriginalShaderMatrixArray(owner,0u,matrix,1u,2,false,ops);
  for(U i=0;i<32u;++i)check(ops.m.at(matrix+64u+4u*i)==i%16u);
  WriteOriginalShaderMatrixArray(owner,0u,matrix,0u,-1,true,ops);
  for(U i=0;i<16u;++i)check(ops.m.at(matrix+4u*i)==i);
}
