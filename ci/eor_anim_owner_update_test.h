#pragma once
#include "eor_anim_owner_update.h"
#include "eor_anim_motion_delta.h"
#include <cstdlib>
#include <map>
#include <vector>

namespace eor_anim_owner_update_test {
using namespace hulk::eor::shared_anim;
using U=std::uint32_t;
constexpr U O=0x2000u,P=0x5000u,R=0x5100u,S=0x5200u,TR=0x1050u,ANG=0x1060u,L=0x106cu,F=0x82e67e70u;
struct Ops {
  std::map<U,U> words;std::vector<U> trace;U alloc=0x9000u;
  U ReadWord(U a){return words.at(a);} U ReadByte(U a){return words.at(a);}
  void WriteWord(U a,U x){words[a]=x;} void WriteByte(U a,U x){words[a]=x;}
  float fl(U a){return std::bit_cast<float>(ReadWord(a));}
  void push(std::initializer_list<U> a){trace.insert(trace.end(),a);}
  U AllocateBlock(U size,U bucket){push({2u,size,bucket});alloc+=16u;return alloc;}
  void ReleaseBlock(U ptr,U size,U bucket){push({3u,ptr,size,bucket});}
  void UpdateTrack(U o,U t,U tr,U rot,U ranges){
    push({1u,o,t,tr,rot,ranges});
    for(U i=0;i<3u;++i){WriteWord(tr+4u*i,std::bit_cast<U>(fl(tr+4u*i)+fl(t+32u+4u*i)));WriteWord(rot+4u*i,std::bit_cast<U>(fl(rot+4u*i)+fl(t+48u+4u*i)));}
    if(ReadWord(t+64u))AppendOriginalAnimationRange(ranges,t,0.f,2.f,*this);
    WriteWord(ReadWord(t+68u)+16u,0u);
    WriteWord(F,ReadWord(F)+ReadWord(t+76u));
  }
};
inline Ops Fixture(unsigned mode) {
  Ops ops;auto& m=ops.words;const auto bits=[](float f){return std::bit_cast<U>(f);};
  const U n=mode%3u,stamp=mode%2u?0xffffffffu:37u;
  m={{O+4u,123u},{O+16u,999u},{O+32u,111u},{O+40u,stamp-1u},{O+44u,11u},
     {O+56u,n?0x3000u:0u},{O+64u,0u},{O+84u,1u},{O+85u,mode%5u!=0u},
     {O+144u,mode%2u},{F,stamp},{L,0xdeadbeefu}};
  for(U i=0;i<14u;++i)m[O+88u+4u*i]=bits(float(i)-5.f);
  for(U base:{P,R,S,TR,ANG})for(U i=0;i<3u;++i)m[base+4u*i]=bits(float(i+1u)*.5f);
  for(U j=0;j<n;++j) {
    const U node=0x3000u+j*32u,t=0x4000u+j*256u,res=0x6000u+j*256u,ev=0xb000u+j*256u;
    m[node+24u]=t;m[node+16u]=j+1u<n?node+32u:0u;
    m[t+8u]=j?0x800u:0u;m[t+64u]=mode%2u;m[t+68u]=node;m[t+76u]=j;
    m[t+92u]=bits(-1.f);m[t+168u]=res;m[res+176u]=ev|1u;m[res+180u]=2u;
    m[ev+68u]=1u;m[ev+148u]=2u;
    for(U k=0;k<3u;++k){m[t+32u+4u*k]=bits(float(k+1u));m[t+48u+4u*k]=bits(float(k+1u)*.25f);}
  }
  return ops;
}
inline std::uint64_t Digest(const Ops& ops) {
  std::uint64_t h=14695981039346656037ull;
  const auto mix=[&](U x){h=(h^x)*1099511628211ull;};
  mix(static_cast<U>(ops.words.size()));for(auto [a,x]:ops.words){mix(a);mix(x);}
  mix(static_cast<U>(ops.trace.size()));for(auto x:ops.trace)mix(x);return h;
}
} // namespace eor_anim_owner_update_test

inline void TestOriginalAnimationOwnerUpdate() {
  using namespace eor_anim_owner_update_test;
  // Expected digests of original PPC body with deterministic track
  // boundaries; no assertion of native resource or game ABI equivalence.
  constexpr std::uint64_t expected[]={0x719d40978198ab4eull,0x5192c2606bbced5bull,0xf9772b2dc9dde1d3ull,0xcb873ce2843ffcfbull,0xdb849dcee15f8d1full,0x40b0122cf22c7e70ull,0x21808ddd18ba530eull,0x8980961690a1465ull,0x2340fe136ecde1d3ull,0xcb873ce2843ffcfbull,0x5a64e21491b27f40ull,0x2b07fa7cbaf5b268ull};
  for(unsigned i=0;i<12u;++i) {
    auto ops=Fixture(i);
    UpdateOriginalAnimationOwnerWitness(O,i&1u?P:0u,i&2u?R:0u,S,TR,ANG,L,ops);
    if(Digest(ops)!=expected[i])std::abort();
  }
}
