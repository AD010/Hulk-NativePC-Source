#pragma once
#include "eor_anim_owner_update.h"
#include "eor_anim_track_update_test.h"

namespace eor_anim_connected_update_test {
using namespace hulk::eor::shared_anim;
using eor_track_update_test::U;
constexpr U O=eor_track_update_test::O,T=eor_track_update_test::T;
constexpr U P=0x5000u,R=0x6000u,S=0x5200u,TR=0x1050u,ANG=0x1060u,L=0x106cu,LOCAL=0xef0u,F=0x82e67e70u;
struct Ops : eor_track_update_test::Ops {
  void AppendRange(U t,float b,float e){AppendOriginalAnimationRange(LOCAL,t,b,e,*this);}
  void UpdateTrack(U owner,U track,U tr,U rot,U destination){
    push({1u,owner,track,tr,rot,destination});
    UpdateOriginalAnimationTrackWitness(owner,track,tr,rot,destination,LOCAL,*this);
  }
};
inline Ops Fixture(unsigned mode) {
  Ops ops;static_cast<eor_track_update_test::Ops&>(ops)=eor_track_update_test::Fixture(mode);
  auto& m=ops.words;
  m[O+4u]=123u;m[O+16u]=0u;m[O+32u]=0u;m[O+40u]=36u;m[O+44u]=0u;
  m[O+56u]=0x8000u;m[O+85u]=1u;m[0x8010u]=0u;m[0x8018u]=T;
  m[L]=m[LOCAL]=0xdeadbeefu;m[0x40b0u]=0xc001u;m[0xc044u]=1u;
  for(U i=0;i<3u;++i){m[S+4u*i]=0x3f800000u;m[ANG+4u*i]=0u;m[TR+4u*i]=0u;m[O+112u+4u*i]=0u;m[O+124u+4u*i]=0u;}
  return ops;
}
} // namespace eor_anim_connected_update_test

inline void TestOriginalAnimationConnectedUpdate() {
  using namespace eor_anim_connected_update_test;
  // Digests from executing both original method bodies, with modeled
  // lower sampling, allocation, callbacks and resource ABI boundaries.
  constexpr std::uint64_t expected[]={0x186e2227a6ea51fbull,0x9699b569142ed2acull,0x26ca4279df884804ull,0x7be86f59455e54f7ull,0x3ad68f09988a25b6ull,0xf8977d62186ba9a0ull,0x40276406edd71882ull,0xf272c572aac6d949ull,0x1f5597c08ef625f9ull,0x27b57565ea0e12f2ull};
  for(unsigned i=0;i<10u;++i){
    auto ops=Fixture(i);
    UpdateOriginalAnimationOwnerWitness(O,i&1u?P:0u,i&2u?R:0u,S,TR,ANG,L,ops);
    if(eor_track_update_test::Digest(ops)!=expected[i])std::abort();
  }
}
