#pragma once
#include "eor_anim_object_state.h"
#include <cstdlib>
#include <limits>

inline void TestOriginalAnimationObjectState() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  const auto word=[](std::span<const std::byte> b,std::size_t off) {
    std::uint32_t v=0;
    for(unsigned i=0;i<4;++i)v=(v<<8u)|std::to_integer<std::uint32_t>(b[off+i]);
    return v;
  };
  std::array<std::byte,164> object;
  object.fill(std::byte{0xa5});
  InitAnimationObject32(object,0x12345678u);
  check(word(object,0)==0x12345678u && word(object,28)==0u);
  check(word(object,32)==UINT32_MAX && word(object,44)==UINT32_MAX);
  check(word(object,48)==0u && word(object,52)==0u && word(object,56)==0u && word(object,60)==0u);
  check(word(object,68)==0x3f800000u && word(object,72)==0x3f800000u);
  check(word(object,84)==0xa5010001u && word(object,144)==0x01a5a5a5u);
  check(word(object,88)==0xa5a5a5a5u && word(object,140)==0xa5a5a5a5u && word(object,156)==0xa5a5a5a5u);
  check(word(object,112)==0u && word(object,132)==0u && word(object,160)==0u);
  std::array<std::byte,212> track_bytes;
  track_bytes.fill(std::byte{0x5a});InitAnimationTrack32(track_bytes);
  check(word(track_bytes,0)==0x42700000u && word(track_bytes,8)==253u);
  check(word(track_bytes,12)==0x0000015au && word(track_bytes,24)==0x3da3d70au);
  check(word(track_bytes,32)==0x3c23d70au && word(track_bytes,168)==0u);
  check(word(track_bytes,184)==0u && word(track_bytes,188)==0u && word(track_bytes,192)==0x5a5a5a5au);
  TrackPhaseState track{3.f,-1.f,9u,1.f,60.f,0u};
  check(ReadTrackPhase(nullptr,0)==0.f && ReadTrackPhase(&track,7)==.5f);
  check(ReadSecondaryTrackPhase(&track,7)==0.f);
  check(std::isinf(ReadTrackPhase(&track,1)));
  check(FrameCountMinusOne(0)==-1.f && FrameCountMinusOne(0x80000001u)==-2147483648.f);
  const float step=std::bit_cast<float>(0x3c888889u);
  check(SetTrackPhase(&track,7,.5f,256,0,17,1.f,step));
  check(track.frame==3.f && track.stamp==9 && track.secondary_frame==-1.f);
  check(SetTrackPhase(&track,7,0.f,257,1,17,1.f,step));
  check(track.frame==0.f && track.stamp==17 && track.secondary_frame==5.f);
  track.flag13=1;
  check(SetTrackPhase(&track,7,0.f,0,1,18,1.f,step) && track.secondary_frame==0.f);
  track.flag13=0;
  check(SetTrackPhase(&track,1,0.f,0,1,18,1.f,step) && track.secondary_frame==0.f);
  check(!SetTrackPhase(&track,0,0.f,0,1,18,1.f,step));
  check(SetTrackPhase(nullptr,7,.5f,1,1,17,1.f,step));
}
