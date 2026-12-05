#pragma once
#include "eor_anim_track_sampling.h"
#include <cstdlib>
#include <map>

inline void TestOriginalAnimationTrackSampling() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<std::uint32_t,std::uint32_t> words;
    unsigned calls=0;
    std::uint32_t ReadWord(std::uint32_t addr){return words.at(addr);}
    std::uint32_t ReadByte(std::uint32_t addr){return words.at(addr);}
    std::array<std::uint32_t,3> SampleVector(std::uint32_t token,std::uint32_t frame){
      if(token!=0x9000u || frame!=0x3fc00000u)std::abort();
      ++calls;return {0x3f800000u,0x40000000u,0x40400000u};
    }
  } ops;
  constexpr std::uint32_t t=0x2000u,r=0x3000u,model=0x6000u;
  ops.words={{t+12u,0},{t+168u,r},{t+84u,0x3fc00000u},{r+20u,4},{r+112u,0},
    {r+56u,0x4001u},{0x4000u,0},{0x4004u,0x40000000u},{0x4008u,0x40800000u},{0x400cu,0x40c00000u},
    {r+52u,0x3f800000u},{r+140u,0x40000000u},{r+48u,0x41000000u},
    {r+68u,0x40000000u},{r+72u,0x40800000u},{r+76u,0x40c00000u},{t+8u,0x1005u}};
  check(SampleOriginalTrackAngle(t,ops)==0.f);
  ops.words[t+12u]=1;
  check(SampleOriginalTrackAngle(t,ops)==7.f);
  ops.words[r+112u]=0x400u;
  check(SampleOriginalTrackAngle(t,ops)==8.f);
  check((SampleOriginalMotionVector(model,t,ops)==std::array<float,3>{1.f,0.f,3.f}));
  ops.words[t+8u]=5u;
  ops.words.insert({{model+28u,0x7000u},{0x7018u,1u},{r+152u,0x5001u},{0x5008u,0xffffffffu},
      {t+192u,0x8000u},{0x8004u,0x9000u},{t+211u,1u}});
  check((SampleOriginalMotionVector(model,t,ops)==std::array<float,3>{-1.f,0.f,3.f}));
  check(ops.calls==1u);
  float pending=2.f;
  check(AdvanceOriginalUnlinkedFrame(4.f,1.f,2.f,1.f,.5f,6.f,pending)==6.f && pending==0.f);
  pending=2.f;
  check(AdvanceOriginalUnlinkedFrame(4.f,1.f,2.f,1.f,.5f,8.f,pending)==7.f && pending==0.f);
}
