#pragma once
#include "eor_anim_pool_lifecycle.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationPoolLifecycle() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> words;std::vector<U> trace;
    U ReadWord(U a){return words.at(a);}
    void WriteWord(U a,U x){words[a]=x;trace.insert(trace.end(),{1u,a,x});}
    void ReleaseBacking(U a){trace.insert(trace.end(),{2u,a});}
    U AllocateBacking(U a,U b){trace.insert(trace.end(),{3u,a,b});return 0u;}
    void DestroyPoolLock(U a){trace.insert(trace.end(),{4u,a});}
  } ops;
  constexpr U manager=0x82ed2848u,storage=manager+224u,block=0x5000u,page=0x10000u;
  ops.words={{storage,block},{storage+4u,page},{storage+8u,28u},{storage+12u,2u},
      {block,0u},{block+4u,0xdeadbeefu},{page,0u},{0x82ed2844u,1u},
      {0x82ed2840u,manager},{0x82ed2960u,1u},{manager,0x6000u}};
  check(TakeOriginalPoolStorageBlock(storage,ops)==block);
  check(ops.words.at(storage)==0u && ops.words.at(storage+12u)==3u);
  ReturnOriginalPoolStorageBlock(storage,block,ops);
  check(ops.words.at(storage)==block && ops.words.at(storage+12u)==2u);
  check(ops.words.at(block+4u)==0xdeadbeefu);
  check((ops.trace==std::vector<U>{1,storage,0,1,storage+12u,3,1,block,0,
      1,storage,block,1,storage+12u,2}));
  ops.trace.clear();ReturnOriginalPoolStorageBlock(storage,0u,ops);check(ops.trace.empty());
  check(TakeOriginalPoolStorageBlock(storage,ops)==block);
  ops.trace.clear();check(TakeOriginalPoolStorageBlock(storage,ops)==0u);
  check((ops.trace==std::vector<U>{3,4096,16}));
  ops.trace.clear();ShutdownOriginalPoolManager(ops);
  check((ops.trace==std::vector<U>{1,0x82ed2844u,0,4,manager+244u,1,storage,0,
      2,page,1,storage+4u,0,1,storage+12u,0}));
  check(ops.words.at(0x82ed2840u)==manager && ops.words.at(0x82ed2960u)==1u &&
      ops.words.at(manager)==0x6000u);
}
