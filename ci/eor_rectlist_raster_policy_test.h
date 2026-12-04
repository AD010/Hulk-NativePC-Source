#pragma once
#include "../native_port/src/eor_rectlist_raster_policy.h"
#include <cassert>
inline void TestReferenceRectRasterPolicy() {
  using namespace hulk::eor::xdk;
  constexpr uint32_t preserve=(1u<<2u)|(1u<<13u)|(1u<<15u)|(1u<<16u)|(1u<<19u)|(1u<<20u);
  unsigned cases=0;
  for(uint32_t cull=0;cull<4u;++cull)for(uint32_t mode=0;mode<4u;++mode)
    for(uint32_t front=0;front<8u;++front)for(uint32_t back=0;back<8u;++back)
      for(uint32_t offset=0;offset<4u;++offset) {
        const uint32_t raw=preserve|cull|(mode<<3u)|(front<<5u)|(back<<8u)|(offset<<11u);
        assert(ReferenceRectRasterWord(raw)==preserve);
        assert(RectFlatSource(raw)==2u);
        assert(RectFlatSource(raw&~(1u<<19u))==1u);
        ++cases;
      }
  assert(cases==4096u);
  assert(ReferenceRectDepthWord(0xffffffffu)==0xffffff7fu);
  assert(ReferenceRectDepthWord(0)==0);
}
