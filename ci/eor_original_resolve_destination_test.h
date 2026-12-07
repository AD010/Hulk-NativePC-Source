#pragma once
#include "../native_port/src/eor_original_resolve_destination.h"
#include <cstdlib>
#include <iostream>
namespace hulk::eor::tests::resolve_destination {
using namespace hulk::eor::xdk;
inline void Check(bool yes){if(!yes)std::abort();}
inline uint32_t Rotl(uint32_t v,unsigned s){return (v<<s)|(v>>(32u-s));}
inline void Test(){
  // Independent arithmetic transcription of the mapped USA PPC path:
  // rlwinm/clrlwi extracts destination width/height, low format index.
  uint32_t rng=1;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  for(unsigned i=0;i<100000u;++i){
    const auto sz=next()&0x03ffffffu,fmt=next(),border=next()&0x7fffffffu;
    const auto dim=(next()&~0x600u)|0x200u;
    const auto d=DecodeOriginalResolveDestination(0x1000,fmt,sz,border,dim);
    const auto bias=(Rotl(border,2)&2u)+1u;
    Check(d && d->width==(sz&0x1fffu)+bias &&
          d->height==(Rotl(sz,19)&0x1fffu)+bias && d->format==(Rotl(fmt,1)&126u)/2u);
    Check(!DecodeOriginalResolveDestination(0x1000,fmt,sz,border|0x80000000u,dim));
    Check(!DecodeOriginalResolveDestination(0x1000,fmt,sz|0x4000000u,border,dim));
    for(uint32_t type:{0u,2u,3u})
      Check(!DecodeOriginalResolveDestination(0x1000,fmt,sz,border,(dim&~0x600u)|(type<<9u)));
  }
  std::array<std::byte,20> bytes{};
  auto put=[&](size_t at,uint32_t v){for(unsigned i=0;i<4;++i)bytes[at+i]=std::byte((v>>(24u-8u*i))&255u);};
  put(0,0xfffff016u);put(4,2047u|(2047u<<13u));put(8,0u);put(16,0x200u);
  unsigned reads=0;
  const auto read=[&](uint32_t a,std::byte* p,size_t n){++reads;Check(a==0x1020u && n==20u);for(size_t i=0;i<n;++i)p[i]=bytes[i];return true;};
  Check(ReadOriginalResolveDestination(0x1000,read)==OriginalResolveDestination{0x1000,2048,2048,22});
  Check(!ReadOriginalResolveDestination(0,read) && !ReadOriginalResolveDestination(1,read) && !ReadOriginalResolveDestination(0xffffffd0u,read));
  Check(reads==1u);
  Check(!ReadOriginalResolveDestination(0x1000,[](uint32_t,std::byte*,size_t){return false;}));
  std::cout<<"100000 destination descriptor comparisons and guarded read checks passed\n";
}
} // namespace hulk::eor::tests::resolve_destination
