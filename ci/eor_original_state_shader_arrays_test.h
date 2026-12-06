#pragma once
#include "eor_original_state_transition.h"
#include "eor_original_shader_array.h"
#include "eor_original_committed_state.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalStateShaderArrays() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> events;U query=0,type=0,result=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a);} U ReadHalf(U a){return m.at(a);}
    void WriteWord(U a,U x){m[a]=x;}
    void ConstructStateArgument(U,U){}
    U QueryStateEvent(U,U a){events.push_back(m.at(a));return query;}
    U CallStateResultVirtual(U f,U){return f==0xb000u?type:result;}
    void ReleaseStateResult(U){}
    void NotifyStateEvent(U owner,U event){events.push_back(m.at(event));if(m.at(event)==0x5850eb22u)m.at(owner+124u)=0x3100u;}
    void DestroyStateArgument(U){}
    void DestroyStateTemporary(U){}
  } ops;
  constexpr U owner=0x2000u,scratch=0x1000u;
  ops.m={{owner+124u,0x3000u},{0x3018u,1u},{0x3118u,77u},{0x5000u,0x6000u},{0x602cu,0xb000u},{0x6040u,0xb004u}};
  check(TransitionOriginalStateWitness(owner,1u,0u,scratch,ops)==0u && ops.events.empty());
  ops.query=0x5000u;ops.type=1u;ops.result=0x100u;
  check(TransitionOriginalStateWitness(owner,2u,0u,scratch,ops)==1u);
  check(ops.m.at(0x3018u)==1u && ops.m.at(0x3118u)==77u && (ops.events==std::vector<U>{0x29c05d30u}));
  ops.events.clear();ops.result=0x101u;
  check(TransitionOriginalStateWitness(owner,2u,0u,scratch,ops)==1u);
  check((ops.events==std::vector<U>{0x29c05d30u,0x5850eb22u,0x5c71a331u}));
  check(ops.m.at(0x3018u)==1u && ops.m.at(0x3118u)==2u && ops.m.at(scratch+144u)==owner);
  const auto read=[&](U a)->std::optional<U>{
    const auto it=ops.m.find(a);if(it==ops.m.end())return {};return it->second;
  };
  check(ReadOriginalCommittedState(owner,read)==2u);
  ops.m[owner+124u]=0u;check(!ReadOriginalCommittedState(owner,read));
  ops.m[owner+124u]=0xfffffff0u;check(!ReadOriginalCommittedState(owner,read));
  check(!ReadOriginalCommittedState(0xffffffc0u,read));
  ops.m[owner+124u]=0x3100u;
  std::optional<U> required=2u;
  MergeOriginalStateRecoveryRequirement(required,2u);check(required==2u);
  MergeOriginalStateRecoveryRequirement(required,{});check(!required);
  MergeOriginalStateRecoveryRequirement(required,2u);check(!required);
  ops.m[owner+8u]=0x10000u;
  constexpr U dest=0x10000u+1024u*16u;
  for(U i=0;i<8u;++i)ops.m[dest+4u*i]=0xdeadbeefu;
  ops.m[0x4000u]=0x3f800000u;ops.m[0x4004u]=0x40000000u;
  WriteOriginalShaderArray(owner,0xffffffffu,0x4000u,1u,2,OriginalShaderArrayShape::Float1,ops);
  check(ops.m.at(dest)==0x3f800000u && ops.m.at(dest+16u)==0x40000000u && ops.m.at(dest+4u)==0xdeadbeefu);
  WriteOriginalShaderArray(owner,0xffffffffu,0x4000u,1u,-1,OriginalShaderArrayShape::Float4,ops);
  check(ops.m.at(dest)==0x3f800000u);
  ops.m[owner]=0x7000u;ops.m[0x7012u]=1024u;ops.m[0x7018u]=0xfeu;
  check(ReadOriginalShaderDescriptorByte(owner,ops)==0xfeu);
  WriteOriginalDescriptorPair(owner,0u,0x12345678u,ops);
  check(ops.m.at(dest)==0x12345678u && ops.m.at(dest+4u)==0u && ops.m.at(dest+8u)==0xdeadbeefu);
  ReadOriginalDescriptorWord(owner,0u,0x4000u,ops);check(ops.m.at(0x4000u)==0x12345678u);
}
