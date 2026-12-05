#pragma once
#include "eor_anim_sample.h"
#include <cstdlib>
#include <map>

inline void TestOriginalAnimationSamples() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  check(ReadAnimationBits(0x89abcdefu,0x01234567u,0,32)==0x89abcdefu);
  check(ReadAnimationBits(0x80000000u,1u,31,2)==3u);
  check(ReadAnimationBits(0xffffffffu,0xffffffffu,31,0)==0u);
  struct Ops {
    std::map<std::uint32_t,std::uint32_t> words;
    std::uint32_t mirror=1,calls=0;
    std::uint32_t ReadWord(std::uint32_t a){return words.at(a);}
    std::uint32_t ReadByte(std::uint32_t a){if(a!=0x30d3u)std::abort();return mirror;}
    auto SampleQuaternion(std::uint32_t h,std::uint32_t f){if(h!=0xa000u||f!=0x3f800000u)std::abort();++calls;return std::array<std::uint32_t,4>{1u,2u,3u,4u};}
    auto SampleVector(std::uint32_t h,std::uint32_t f){if(h!=0xb000u||f!=0x3f800000u)std::abort();++calls;return std::array<std::uint32_t,3>{1u,2u,3u};}
  } ops;
  ops.words={{0x201c,0x4000},{0x4018,0}};
  check((SampleOriginalTrack<false>(0x2000u,0x3000u,ops)==std::array<std::uint32_t,3>{0,0,0}));
  check((SampleOriginalTrack<true>(0x2000u,0x3000u,ops)==std::array<std::uint32_t,4>{0,0,0,0x3f800000u}));
  ops.words.insert({{0x30a8,0x5000},{0x5098,0x6001},{0x6000,1},{0x6008,1},{0x50a4,0x7000},{0x7000,0x8000},{0x8004,0x3f800000},{0x8008,0x40000000},{0x800c,0x40400000},{0x8010,0x40800000},{0x30c0,0x9000},{0x9000,0xa000},{0x9004,0xb000},{0x3054,0x3f800000}});
  ops.words[0x4018]=1;
  check((SampleOriginalTrack<false>(0x2000u,0x3000u,ops)==std::array<std::uint32_t,3>{0xbf800000u,0x40000000u,0x40400000u}));
  check((SampleOriginalTrack<true>(0x2000u,0x3000u,ops)==std::array<std::uint32_t,4>{0x3f800000u,0xc0000000u,0xc0400000u,0x40800000u}));
  ops.words[0x6000]=ops.words[0x6008]=0xffffffffu;
  check((SampleOriginalTrack<false>(0x2000u,0x3000u,ops)==std::array<std::uint32_t,3>{0x80000001u,2u,3u}));
  check((SampleOriginalTrack<true>(0x2000u,0x3000u,ops)==std::array<std::uint32_t,4>{1u,0x80000002u,0x80000003u,4u}));
  check(ops.calls==2);
}
