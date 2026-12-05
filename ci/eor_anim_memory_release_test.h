#pragma once
#include "eor_anim_memory_release.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationMemoryRelease() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> words;
    std::vector<U> trace;
    U ReadWord(U a){return words.at(a);}
    void WriteWord(U a,U x){words[a]=x;trace.insert(trace.end(),{1u,a,x});}
    void LockPool(U a,U b){trace.insert(trace.end(),{2u,a,b});}
    void UnlockPool(U a){trace.insert(trace.end(),{3u,a});}
    void ReleaseBlock(U a,U b,U c){trace.insert(trace.end(),{4u,a,b,c});}
    void ReleaseManagedResource(U a,U b){trace.insert(trace.end(),{5u,a,b});}
    void CallResourceVirtual(U f,U a){trace.insert(trace.end(),{6u,f,a});if(f==0xa000u)words.at(a+16u)=1u;}
  } ops;
  constexpr U manager=0x2000u,block=0x3000u,pool=0x4000u,other=0x4100u;
  ops.words={{manager,other},{manager+216u,0xffffffffu},{manager+212u,0u},
      {other,12u},{other+4u,pool},{pool,212u},{pool+4u,0u},{pool+8u,0x3100u},{pool+20u,2u}};
  for(U i=0;i<212u;i+=4u)ops.words[block+i]=0xc0000000u+i;
  ReleaseOriginalPoolBlock(manager,block,212u,0u,ops);
  check((ops.trace==std::vector<U>{2u,manager+244u,0xffffffffu,1u,manager+212u,pool,
      1u,manager+216u,212u,1u,block,0x3100u,1u,pool+20u,1u,1u,pool+8u,block,3u,manager+244u}));
  for(U i=4u;i<212u;i+=4u)check(ops.words.at(block+i)==0xc0000000u+i);
  ops.trace.clear();ReleaseOriginalPoolBlock(manager,0x3200u,212u,0u,ops);
  check((ops.trace==std::vector<U>{2u,manager+244u,0xffffffffu,1u,0x3200u,block,
      1u,pool+20u,0u,1u,pool+8u,0x3200u,3u,manager+244u}));
  ops.trace.clear();ReleaseOriginalPoolBlock(manager,0u,212u,0u,ops);check(ops.trace.empty());
  constexpr U owner=0x5000u,track=0x6000u,res=0x7000u,table=0x8000u;
  ops.words[owner+28u]=res;ops.words[res+24u]=2u;ops.words[track+192u]=table;
  for(U i=0;i<6u;++i)ops.words[table+4u*i]=0xb000u+4u*i;
  ReleaseOriginalTrackDecoderStorage(owner,track,ops);
  check((ops.trace==std::vector<U>{4u,0xb000u,124u,18u,4u,0xb008u,132u,26u,
      4u,0xb004u,132u,26u,4u,0xb00cu,124u,18u,4u,0xb014u,132u,26u,
      4u,0xb010u,132u,26u,4u,table,24u,24u,1u,track+192u,0u}));
  ops.trace.clear();ReleaseOriginalTrackDecoderStorage(owner,track,ops);check(ops.trace.empty());
  constexpr U vt=0x8800u;ops.words[res]=vt;ops.words[res+8u]=0u;ops.words[res+16u]=5u;
  ops.words[vt+64u]=0xa000u;ops.words[vt+60u]=0xa004u;
  ReleaseOriginalAnimationResource(res,ops);
  check((ops.trace==std::vector<U>{6u,0xa000u,res,1u,res+16u,0u,6u,0xa004u,res}));
  ops.trace.clear();ops.words[res+8u]=manager;ReleaseOriginalAnimationResource(res,ops);
  check((ops.trace==std::vector<U>{5u,manager,res}));
}
