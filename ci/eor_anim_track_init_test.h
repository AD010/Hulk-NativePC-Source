#pragma once
#include "eor_anim_track_init.h"
#include <cstdlib>

inline void TestOriginalAnimationTrackInit() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::array<std::byte,152> data{};
    std::uint32_t released=0,reads=0,auxbyte=0;
    void ReleaseResource(std::uint32_t h){released=h;}
    std::span<const std::byte,152> ResourceBytes(std::uint32_t){return data;}
    std::uint32_t ReadByte(std::uint32_t){reads|=1;return auxbyte;}
    std::uint32_t ReadWord(std::uint32_t){reads|=2;return 0x12340000u;}
  } ops;
  std::array<std::byte,212> track{};
  for(unsigned tag=0;tag<4;++tag) {
    track.fill(std::byte{0xa5});ops.data.fill(std::byte{0x5a});ops.reads=0;
    TrackStoreWord(track,168,7);TrackStoreWord(ops.data,4,0x1000u+tag);
    TrackStoreWord(ops.data,144,0x40000000u);TrackStoreWord(ops.data,148,0x40400000u);
    InitializeTrack32(track,10,0,7,0,ops);
    check(ops.released==7 && TrackLoadWord(track,168)==7);
    check(TrackLoadWord(track,76)==0xffffffffu && TrackLoadWord(track,72)==10);
    check(TrackLoadWord(track,136)==0x7f7fffffu && TrackLoadWord(track,88)==0xbf800000u);
    check(TrackLoadWord(track,156)==0x40000000u && TrackLoadWord(track,160)==0x40400000u && TrackLoadWord(track,164)==0x40000000u);
    check(TrackLoadWord(track,196)==(tag==0?0x12340000u:tag==1?0x1000u:0x1000u+tag));
    check(ops.reads==(tag==0?2u:0u));
    check(std::equal(track.begin(),track.begin()+48,ops.data.begin()+104));
    check(TrackLoadWord(track,184)==0xa5a5a5a5u && TrackLoadWord(track,188)==0xa5a5a5a5u);
  }
  ops.auxbyte=1;ops.reads=0;InitializeTrack32(track,1,8,7,5,ops);
  check(ops.reads==1 && TrackLoadWord(track,196)==8);
  track.fill(std::byte{0xa5});ops.reads=0;InitializeTrack32(track,1,8,0,5,ops);
  check(ops.reads==0 && TrackLoadWord(track,0)==0x3f800000u && TrackLoadWord(track,4)==0xa5a5a5a5u);
  check(TrackLoadWord(track,196)==8 && TrackLoadWord(track,76)==4 && track[209]==std::byte{1});
}
