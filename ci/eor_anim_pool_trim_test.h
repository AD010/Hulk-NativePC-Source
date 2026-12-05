#pragma once
#include "eor_anim_pool_trim.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationPoolTrim() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> released;
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U x){m[a]=x;}
    void ReleaseBacking(U a){released.push_back(a);}
  } ops;
  constexpr U st=0x4000,p=0x10000,q=0x14010,r=0x18000;
  constexpr U a=p+8,b=p+2052,c=q+2052;
  ops.m={{st,a},{st+4,p},{st+8,2044},{st+12,3},{p,q},{p+4,99},
    {q,r},{q+4,99},{r,0},{r+4,99},{a,c},{c,b},{b,0}};
  TrimOriginalPoolStorage(st,ops);
  check((ops.released==std::vector<U>{p}));
  check(ops.m.at(st)==c && ops.m.at(c)==0 && ops.m.at(st+4)==r &&
      ops.m.at(r)==q && ops.m.at(q)==0 && ops.m.at(st+12)==3);
  DestroyOriginalPoolStorage(st,ops);
  check((ops.released==std::vector<U>{p,r,q}));
  check(ops.m.at(st)==0 && ops.m.at(st+4)==0 && ops.m.at(st+12)==0);
  ops.released.clear();ops.m[st]=p;ops.m[p]=q;ops.m[q]=0;ops.m[st+8]=2045;ops.m[st+12]=7;
  DestroyOriginalPoolStorage(st,ops);
  check((ops.released==std::vector<U>{p,q}) && ops.m.at(st)==0 && ops.m.at(st+12)==7);
  ops.released.clear();ops.m[st+8]=0;TrimOriginalPoolStorage(st,ops);
  check(ops.released.empty() && ops.m.at(st+12)==7);
}
