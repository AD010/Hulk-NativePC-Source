#pragma once
#include "eor_anim_motion_delta.h"
#include <cstdlib>
#include <map>

inline void TestOriginalAnimationMotionDelta() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  OriginalAnimationVector translation{1.f,2.f,3.f};
  float angle=2.f;
  AccumulateOriginalMotionDelta(translation,angle,{4.f,5.f,6.f},0.f,1.f,false,7u,1u,0.f);
  check((translation==OriginalAnimationVector{5.f,7.f,9.f}) && angle==3.f);
  constexpr float tau=0x1.921fb6p+2f;
  angle=0.f;translation={};
  AccumulateOriginalMotionDelta(translation,angle,{1.f,0.f,0.f},3.f,-3.f,false,0u,0u,0.f);
  check(angle==(-3.f+tau)-3.f && translation[0]==1.f);
  angle=0.f;translation={};
  AccumulateOriginalMotionDelta(translation,angle,{1.f,0.f,0.f},1.f,1.f,true,0x401u,3u,7.f);
  const auto sc=OriginalAnimationSinCos(-1.f);
  check(translation[0]==sc[1] && translation[1]==sc[0] && translation[2]==0.f && angle==0.f);
  struct Ops {
    std::map<std::uint32_t,std::uint32_t> mem{{0x2000u,0u}};
    unsigned calls=0,fail=0;
    std::uint32_t ReadWord(std::uint32_t a){return mem.at(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v){mem[a]=v;}
    std::uint32_t AllocateBlock(unsigned size,unsigned bucket){if(size!=12u||bucket!=12u)std::abort();++calls;return calls==fail?0u:0x6000u+calls*16u;}
  } ops;
  AppendOriginalAnimationRange(0x2000u,0x3000u,-0.f,2.f,ops);
  check(ops.mem.at(0x2000u)==0x6020u && ops.mem.at(0x6020u)==0x6010u && ops.mem.at(0x6010u)==0x3000u);
  check(ops.mem.at(0x6014u)==0x80000000u && ops.mem.at(0x6018u)==0x40000000u);
  AppendOriginalAnimationRange(0x2000u,0x3001u,1.f,0.f,ops);
  check(ops.mem.at(0x2000u)==0x6020u && ops.mem.at(0x6024u)==0x6040u && ops.mem.at(0x6044u)==0x6020u && ops.mem.at(0x6028u)==0x6040u);
  Ops failure;failure.fail=1u;
  AppendOriginalAnimationRange(0x2000u,0x3000u,0.f,1.f,failure);
  check(failure.calls==1u && failure.mem.size()==1u);
  failure.calls=0;failure.fail=2u;
  AppendOriginalAnimationRange(0x2000u,0x3000u,0.f,1.f,failure);
  check(failure.calls==2u && failure.mem.at(0x2000u)==0u && failure.mem.at(0x6010u)==0x3000u);
}
