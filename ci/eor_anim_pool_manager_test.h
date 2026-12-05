#pragma once
#include "eor_anim_pool_manager.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationPoolManager() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U x){m.at(a)=x;trace.insert(trace.end(),{1u,a,x});}
    void WriteByte(U a,U x){m.at(a)=x;trace.insert(trace.end(),{2u,a,x});}
    void InitializePoolLock(U a){trace.insert(trace.end(),{3u,a});}
    void ZeroMemory(U a,U n){trace.insert(trace.end(),{4u,a,n});for(U i=0;i<n;i+=4u)m.at(a+i)=0u;}
    void RegisterPoolShutdown(U a){trace.insert(trace.end(),{5u,a});}
  } ops;
  constexpr U manager=0x82ed2848u,pub=0x82ed2840u,flags=0x82ed2960u,mark=0x82ed295cu;
  for(U i=0;i<276u;i+=4u)ops.m[manager+i]=0xaaaaaaaa;
  ops.m[pub]=0;ops.m[pub+4u]=0;ops.m[flags]=0x80u;ops.m[mark]=0;
  check(AcquireOriginalPoolManager(ops)==manager);
  check((ops.trace==std::vector<U>{2,mark,1,1,flags,0x81,1,manager+224,0,
      1,manager+228,0,1,manager+232,0,1,manager+236,0,2,manager+240,0,
      1,manager+232,28,3,manager+244,4,manager,212,1,manager+216,0xffffffffu,
      1,manager+212,0,1,manager+220,0,1,pub+4,1,2,manager+272,0,
      5,0x82cc0710u,1,pub,manager}));
  for(U i=0;i<212u;i+=4u)check(ops.m.at(manager+i)==0);
  ops.trace.clear();check(AcquireOriginalPoolManager(ops)==manager && ops.trace.empty());
  ops.m[pub]=0;ops.trace.clear();ops.m[manager+220u]=9;
  check(AcquireOriginalPoolManager(ops)==manager);
  check((ops.trace==std::vector<U>{2,mark,1,1,pub,manager}) && ops.m.at(manager+220u)==9);
  ops.m[pub]=0x4000u;ops.trace.clear();check(AcquireOriginalPoolManager(ops)==0x4000u && ops.trace.empty());
}
