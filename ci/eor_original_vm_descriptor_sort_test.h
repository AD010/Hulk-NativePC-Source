#pragma once
#include "eor_original_vm_descriptor_sort.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmDescriptorSort(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> seen;
    U ReadWord(U a){return m.at(a);}
    U ReadHalf(U a){return m.at(a);}
    void WriteWord(U a,U v){m.at(a)=v;}
    void CallVmRelocationFinalizer(U f){seen.push_back(f);if(f==1u)WriteWord(0x2008u,0x2018u);}
  };
  const auto check=[](bool b){if(!b)std::abort();};
  U rng=0x55f00du;
  const auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
  for(U n:{0u,1u,2u,32u,33u,41u,42u,128u,512u})for(U mode=0;mode<5u;++mode)for(U budget:{0u,1u,n}){
    Ops ops;std::vector<U> keys,tokens;
    for(U i=0;i<n;++i){const U p=0x4000u+12u*i;
      const U k=mode==0u?i:mode==1u?n-i:mode==2u?0u:mode==3u?random()%8u:random();
      ops.m[p]=k;ops.m[0x1000u+4u*i]=p;keys.push_back(k);tokens.push_back(p);
    }
    descriptor_sort::sort(0x1000u,0x1000u+4u*n,budget,ops);
    std::sort(keys.begin(),keys.end());std::vector<U> actual;
    for(U i=0;i<n;++i){const auto token=ops.ReadWord(0x1000u+4u*i);check(ops.ReadWord(token)==keys[i]);actual.push_back(token);}
    std::sort(actual.begin(),actual.end());check(actual==tokens);
  }
  Ops ops;constexpr U h=0x1000u,start=0x4000u,out=0x3000u;
  ops.m={{h+184u,start},{h+188u,out},{h+192u,start+12u*3u},{h+232u,0x2000u}};
  for(U i=0;i<4u;++i){ops.m[start+12u*i]=4u-i;ops.m[start+12u*i+8u]=i==1u?0u:4u;ops.m[out+4u*i]=0xffffffffu;}
  PrepareOriginalVmHeapRelocations(h,ops);
  check(ops.ReadWord(out)==start+36u&&ops.ReadWord(out+4u)==start+24u&&ops.ReadWord(out+8u)==start&&ops.ReadWord(out+12u)==0xffffffffu);
  ops.m[0x2000u]=1u;ops.m[0x2008u]=0x200cu;ops.m[0x200cu]=2u;ops.m[0x2014u]=0x2018u;ops.m[0x2018u]=3u;ops.m[0x2020u]=0u;
  FinishOriginalVmHeapRelocations(h,ops);check((ops.seen==std::vector<U>{1u,3u}));
}
