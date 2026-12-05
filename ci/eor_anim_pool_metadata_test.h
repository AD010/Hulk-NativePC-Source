#pragma once
#include "eor_anim_pool_metadata.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationPoolMetadata() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;
    void push(std::initializer_list<U> a){trace.insert(trace.end(),a);}
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U x){m[a]=x;push({1,a,x});}
    void LockPool(U a,U b){push({2,a,b});}void UnlockPool(U a){push({3,a});}
    void EraseAuxiliaryNode(U a,U b){push({4,a,b});m.at(a+4u)=0;}
    void InsertTrackKey(U a,U b,U c,U d){push({5,a,b,c,d});}
    U AllocateBacking(U a,U b){push({6,a,b});return 0x10000u;}
  } ops;
  constexpr U manager=0x2000u,table=manager+40u,node=0x4000u,key=0x80000000u,st=manager+224u;
  ops.m={{table+4u,node},{node,0u},{node+4u,0u},{node+20u,key},{node+24u,2u}};
  check(ReleaseOriginalAuxiliaryReference(manager,key,ops)==2u);
  check((ops.trace==std::vector<U>{2,manager+4u,0xffffffffu,1,node+24u,1,3,manager+4u}));
  ops.trace.clear();check(ReleaseOriginalAuxiliaryReference(manager,key,ops)==1u);
  check((ops.trace==std::vector<U>{2,manager+4u,0xffffffffu,4,table,node,3,manager+4u}));
  ops.trace.clear();check(ReleaseOriginalAuxiliaryReference(manager,key,ops)==0u);
  check((ops.trace==std::vector<U>{2,manager+4u,0xffffffffu,3,manager+4u}));
  ops.trace.clear();check(RetainOriginalAuxiliaryReference(manager,key,ops)==1u);
  check((ops.trace==std::vector<U>{2,manager+4u,0xffffffffu,5,table,key,1,0,3,manager+4u}));
  ops.m[table+4u]=node;ops.m[node+24u]=0xffffffffu;
  check(RetainOriginalAuxiliaryReference(manager,key,ops)==0u && ops.m.at(node+24u)==0u);
  ops.m[st]=0;ops.m[st+4u]=0;ops.m[st+8u]=28;ops.m[st+12u]=0;
  const auto a=AllocateOriginalPoolMetadata(manager,ops);
  check(a==0x10000u+4096u-28u*(4088u/28u) && ops.m.at(st+12u)==1);
  const auto b=AllocateOriginalPoolMetadata(manager,ops);
  check(b!=a && ops.m.at(st+12u)==2);
  ops.m[a+4u]=0xdeadbeefu;ops.trace.clear();ReleaseOriginalPoolMetadata(manager,a,ops);
  check(ops.m.at(a+4u)==0xdeadbeefu && ops.m.at(st+12u)==1);
  check(AllocateOriginalPoolMetadata(manager,ops)==a && ops.m.at(st+12u)==2);
  ops.trace.clear();ReleaseOriginalPoolMetadata(manager,0u,ops);check(ops.trace.empty());
}
