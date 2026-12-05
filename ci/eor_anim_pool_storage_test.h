#pragma once
#include "eor_anim_pool_storage.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationPoolStorage() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U backing=0;
    void push(std::initializer_list<U> a){trace.insert(trace.end(),a);}
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U x){m[a]=x;push({1,a,x});}
    U AllocateBacking(U a,U b){push({2,a,b});return backing;}
    void TrimPoolStorage(U a){push({3,a});}
    void DestroyPoolStorage(U a){push({4,a});}
    void ReleasePoolMetadata(U a){push({5,a});}
    void EraseTrackKey(U a,U b){push({6,a,b});}
    void InsertTrackKey(U a,U b,U c,U d){push({7,a,b,c,d});}
  } ops;
  constexpr U st=0x4000,page=0x10000;
  ops.m={{st,0},{st+4,0x20000},{st+8,2044},{st+12,3}};ops.backing=page;
  check(GrowOriginalPoolStorage(st,ops)==page+8);
  check((ops.trace==std::vector<U>{2,4096,16,1,page,0x20000,1,st+4,page,
      1,page+2052,0,1,st,page+2052,1,st+12,4}));
  ops.trace.clear();ops.m[st]=0;ops.m[st+8]=2045;
  check(GrowOriginalPoolStorage(st,ops)==page);
  check((ops.trace==std::vector<U>{2,2045,16,1,st+12,5}));
  ops.trace.clear();ops.backing=0;check(GrowOriginalPoolStorage(st,ops)==0);
  check((ops.trace==std::vector<U>{2,2045,16}));
  constexpr U mgr=0x2000,p1=0x5000,p2=0x5100,p3=0x5200;
  for(U b=0;b<53;++b)ops.m[mgr+4*b]=0;
  ops.m[mgr]=p1;ops.m[mgr+212]=p2;ops.m[mgr+220]=3;
  ops.m[p1+4]=p2;ops.m[p1+20]=0;ops.m[p2+4]=p3;ops.m[p2+20]=0;
  ops.m[p3+4]=0;ops.m[p3+20]=0;ops.trace.clear();TrimOriginalUnusedPools(mgr,ops);
  check((ops.trace==std::vector<U>{3,p1+8,1,mgr,p2,4,p1+8,5,p1,1,mgr+220,2,
      3,p2+8,3,p3+8,1,p2+4,0,4,p3+8,5,p3,1,mgr+220,1,3,mgr+224}));
  constexpr U owner=0x6000,n1=0x7000,n2=0x7040,n3=0x7080,t1=0x8000,t2=0x8100,t3=0x8200;
  ops.m[owner+52]=n2;ops.m[n2]=n1;ops.m[n2+4]=n3;ops.m[n2+20]=0x80000000;ops.m[n2+24]=t2;
  ops.m[n1]=ops.m[n1+4]=0;ops.m[n1+20]=1;ops.m[n1+24]=t1;
  ops.m[n3]=ops.m[n3+4]=0;ops.m[n3+20]=0xfffffffe;ops.m[n3+24]=t3;
  ops.m[t2+144]=1;ops.trace.clear();SetOriginalTrackLink(owner,0x80000000,0xfffffffe,-0.f,ops);
  check((ops.trace==std::vector<U>{6,t1+184,0x80000000,7,t3+184,0x80000000,t2,0,
      1,t2+144,0xfffffffe,1,t2+148,0x80000000}));
  ops.trace.clear();SetOriginalTrackLink(owner,0x80000000,0xffffffffu,0.f,ops);
  check((ops.trace==std::vector<U>{6,t3+184,0x80000000,1,t2+144,0xffffffff,1,t2+148,0}));
  ops.trace.clear();SetOriginalTrackLink(owner,2,0xffffffffu,0.f,ops);check(ops.trace.empty());
}
