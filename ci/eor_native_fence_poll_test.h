#pragma once
#include "../native_port/src/eor_native_fence_poll.h"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <random>
using hulk::eor::gpu::WaitForObservedNativeFence;
inline void TestBoundedNativeFencePoll() {
  std::mt19937 rng(0x82885958u);
  for(unsigned n=0;n<16384u;++n) {
    unsigned polls=0,yields=0;
    const unsigned ready=rng()%65u,invalid=rng()%65u,budget=rng()%65u;
    const auto read=[&]()->std::optional<bool> {
      const auto p=polls++;
      if(p==invalid)return {};
      return p>=ready;
    };
    const auto wait=[&](){return yields++<budget;};
    const bool actual=WaitForObservedNativeFence(read,wait);
    assert(actual==(ready<invalid && ready<=budget));
    const unsigned stop=(ready<invalid?ready:invalid)<budget?(ready<invalid?ready:invalid):budget;
    assert(polls==stop+1u);
    assert(yields==stop+unsigned(stop<ready && stop<invalid));
  }
  std::cout<<"16384 bounded native fence observation sequences passed\n";
}
