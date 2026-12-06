#pragma once
#include "../native_port/src/eor_exact_shader_digest.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

inline void TestExactShaderDigest() {
  using hulk::eor::aot::detail::ExactShaderDigest;
  using hulk::eor::aot::detail::CachedExactShaderDigest;
  using hulk::crypto::Sha256;
  std::mt19937 rng(0x825f84c0u);
  uint64_t checked=0;
  const auto verify=[&](std::span<const uint8_t> bytes) {
    if(ExactShaderDigest(bytes)!=Sha256(bytes))
      throw std::runtime_error("Exact shader digest cache mismatch");
    ++checked;
  };
  // All tail widths, both cache tiers, and the uncached boundaries.
  for(size_t size: {0u,1u,7u,8u,9u,55u,56u,63u,64u,65u,4095u,4096u,
                    4097u,8192u,16384u,65535u,65536u,65537u,1048576u}) {
    std::vector<uint8_t> bytes(size);
    for(auto& v:bytes)v=static_cast<uint8_t>(rng());
    verify(bytes);verify(bytes);
    if(size)for(size_t j:{size_t{0},size/2,size-1}) {
      bytes[j]^=0xffu;verify(bytes);verify(bytes);
      bytes[j]^=0xffu;verify(bytes);
    }
  }
  std::vector<std::vector<uint8_t>> programs(137);
  for(auto& p:programs) {
    p.resize(4097u+rng()%18000u);
    for(auto& v:p)v=static_cast<uint8_t>(rng());
  }
  for(unsigned i=0;i<4000;++i) {
    auto& p=programs[rng()%programs.size()];
    if(i%3u==0)p[rng()%p.size()]^=1u;
    verify(p);verify(p);
  }
  // Force every value into a single slot; equality must still be byte-exact.
  std::array<uint8_t,17> a{},b{};b[16]=1;
  for(unsigned i=0;i<1024;++i) {
    const auto& p=i%2u?a:b;
    if(CachedExactShaderDigest<1,64>(p)!=Sha256(p))
      throw std::runtime_error("Shader digest collision mismatch");
    ++checked;
  }
  std::cout<<checked<<" exact shader digest comparisons passed\n";
}
