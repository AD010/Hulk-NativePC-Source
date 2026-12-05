#pragma once
#include "eor_anim_accumulation.h"
#include "eor_anim_update_edges.h"
#include <cstdlib>
#include <map>

inline void TestOriginalAnimationBlendChain() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> words;
    U ReadWord(U a){return words.at(a);} U ReadByte(U a){return words.at(a);}
    void WriteWord(U a,U v){words.at(a)=v;}
  } ops;
  constexpr U owner=0x2000u,track=0x3000u;
  ops.words={{track+200u,0},{owner+76u,0},{track+84u,0x40000000u},{track+88u,0},
    {track+8u,1},{track+207u,0},{track+208u,0}};
  auto w=PrepareOriginalTrackBlendWeights(owner,track,.5f,ops);
  check(w.replace_translation && w.replace_rotation && ops.words.at(track+88u)==0x40000000u);
  OriginalAnimationVector tr{2.f,4.f,6.f},rot{1.f,2.f,3.f};
  const OriginalAnimationVector sample{4.f,5.f,6.f},scale{2.f,3.f,4.f},reference{8.f,8.f,8.f};
  AccumulateOriginalAnimationChannelsWithPresence(tr,rot,sample,4.f,scale,2.f,w.translation,w.rotation,1u,2u,w.replace_translation,w.replace_rotation,reference,true);
  check((tr==OriginalAnimationVector{5.f,2.f,3.f}) && (rot==OriginalAnimationVector{.5f,5.f,1.5f}));
  tr={2.f,4.f,6.f};rot={1.f,2.f,3.f};
  // The prelude saw a translation channel, but a later operation
  // removed the live mask. The old group still decays all three axes.
  AccumulateOriginalAnimationChannelsWithPresence(tr,rot,sample,4.f,scale,2.f,.5f,.5f,0u,0u,true,true,reference,true);
  check((tr==OriginalAnimationVector{1.f,2.f,3.f}) && (rot==OriginalAnimationVector{4.5f,5.f,5.5f}));
  ops.words[track+8u]=0x101u;
  w=PrepareOriginalTrackBlendWeights(owner,track,.5f,ops);
  check(!w.replace_translation && !w.replace_rotation);
  tr={2.f,4.f,6.f};rot={1.f,2.f,3.f};
  AccumulateOriginalAnimationChannelsWithPresence(tr,rot,sample,4.f,scale,2.f,w.translation,w.rotation,0x101u,2u,w.replace_translation,w.replace_rotation,reference,true);
  check((tr==OriginalAnimationVector{6.f,4.f,6.f}) && (rot==OriginalAnimationVector{1.f,6.f,3.f}));
}
