#pragma once
#include "eor_anim_pool_allocate.h"
#include "eor_anim_memory_release.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationPoolAllocate() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U meta=0,grow=0,grow_second=0,growth=0;
    void push(std::initializer_list<U> a){trace.insert(trace.end(),a);}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a);}
    void WriteWord(U a,U x){m[a]=x;push({1,a,x});}
    void WriteByte(U a,U x){m[a]=x;push({2,a,x});}
    void LockPool(U a,U b){push({3,a,b});} void UnlockPool(U a){push({4,a});}
    U AllocatePoolMetadata(U n){push({5,n});return meta;}
    void InitializePoolStorage(U a){for(U i=0;i<16;i+=4)WriteWord(a+i,0);WriteByte(a+16,0);}
    U GrowPoolStorage(U a){push({6,a});return growth++?grow_second:grow;}
    void TrimUnusedPools(U a){push({7,a});}
    void ReleaseBlock(U a,U b,U c){push({8,a,b,c});}
    U ReleaseAuxiliaryReference(U a,U b){push({9,a,b});return m.at(0xa000);}
    void CallResourceVirtual(U f,U a){push({10,f,a});if(f==0xb000)m.at(a+16)=1;}
    void EraseResourceKey(U a,U b){push({11,a,b});}
  } ops;
  constexpr U manager=0x2000,pool=0x4000,block=0x5000;
  ops.m={{manager,pool},{manager+212u,pool},{manager+216u,212u},{pool,212u},
    {pool+4u,0u},{pool+8u,0u},{pool+20u,1u}};
  for(U i=0;i<212;i+=4)ops.m[block+i]=0xab000000u+i;
  ReleaseOriginalPoolBlock(manager,block,212,0,ops);
  check(AllocateOriginalPoolBlock(manager,212,0,ops)==block);
  check(ops.m.at(pool+8u)==0 && ops.m.at(pool+20u)==1);
  for(U i=4;i<212;i+=4)check(ops.m.at(block+i)==0xab000000u+i);
  check((ops.trace==std::vector<U>{3,manager+244u,0xffffffffu,1,block,0,1,pool+20u,0,
      1,pool+8u,block,4,manager+244u,3,manager+244u,0xffffffffu,1,pool+8u,0,
      1,pool+20u,1,4,manager+244u}));
  ops.trace.clear();ops.grow_second=0x5500;
  check(AllocateOriginalPoolBlock(manager,212,0,ops)==0x5500);
  check((ops.trace==std::vector<U>{3,manager+244u,0xffffffffu,6,pool+8u,7,manager,
      6,pool+8u,4,manager+244u}));
  ops.trace.clear();ops.m[manager+3u*4u]=0;ops.m[manager+220u]=1;ops.m[manager+272u]=1;
  check(AllocateOriginalPoolBlock(manager,3,3,ops)==0);
  check((ops.trace==std::vector<U>{3,manager+244u,0xffffffffu,5,28,4,manager+244u}));
  ops.meta=0x4100;ops.growth=0;ops.grow=0x5600;ops.trace.clear();
  check(AllocateOriginalPoolBlock(manager,3,3,ops)==0x5600);
  check(ops.m.at(ops.meta+16u)==4 && ops.m.at(ops.meta+24u)==1 && ops.m.at(manager+220u)==2);
  check(ops.m.at(manager+212u)==ops.meta && ops.m.at(manager+216u)==3);
  constexpr U table=0x6000,n1=0x6100,n2=0x6200;
  ops.m[table]=n1;ops.m[table+4u]=n2;ops.m[n1+12u]=n2;ops.m[n2+12u]=n1;
  ops.trace.clear();DestroyOriginalTrackLinkTable(table,ops);
  check((ops.trace==std::vector<U>{8,n2,28,28,8,n1,28,28,1,table,0,1,table+4u,0}));
  constexpr U res=0x7000,vt=0x8000;
  ops.m[res]=vt;ops.m[res+12u]=7;ops.m[res+16u]=99;ops.m[vt+64u]=0xb000;ops.m[vt+60u]=0xb004;
  ops.m[0xa000]=1;ops.trace.clear();ReleaseOriginalManagedAnimationResource(manager,res,ops);
  check((ops.trace==std::vector<U>{9,manager,7}) && ops.m.at(res+16u)==99);
  ops.m[0xa000]=0;ops.trace.clear();ReleaseOriginalManagedAnimationResource(manager,res,ops);
  check((ops.trace==std::vector<U>{9,manager,7,10,0xb000,res,3,manager+4u,0xffffffffu,
      1,res+16u,0,11,manager+32u,7,4,manager+4u,10,0xb004,res}));
}
