#pragma once
#include "../native_port/src/eor_rectlist_post_vs.h"
#include <cassert>
#include <limits>

inline void TestOriginalFullscreenRectList() {
  using namespace hulk::eor::native;
  for(float depth:{0.f,0.5f,1.f}) {
    const std::array<RectExport4,4> corners{{{-1,-1,depth,1},{1,-1,depth,1},
        {-1,1,depth,1},{1,1,depth,1}}};
    for(uint32_t missing=0;missing<4u;++missing) {
      std::array<uint32_t,3> indices{};
      size_t n=0;
      for(uint32_t i=0;i<4u;++i)if(i!=missing)indices[n++]=i;
      do {
        assert(CoversOriginalFullscreenRectList(corners,indices));
        std::array<RectPostVsVertex<0>,3> input{};
        for(size_t i=0;i<3u;++i)input[i].position=corners[indices[i]];
        const auto expanded=CompleteRectPostVsStrip(input);
        assert(expanded && (*expanded)[3].position==corners[missing]);
        auto partial=corners;partial[indices[0]][0]*=0.5f;
        assert(!CoversOriginalFullscreenRectList(partial,indices));
        auto nonuniform=corners;nonuniform[indices[0]][2]=depth==0.f?1.f:0.f;
        assert(!CoversOriginalFullscreenRectList(nonuniform,indices));
        auto invalid=corners;invalid[indices[1]][3]=2.f;
        assert(!CoversOriginalFullscreenRectList(invalid,indices));
      } while(std::next_permutation(indices.begin(),indices.end()));
    }
    assert(!CoversOriginalFullscreenRectList(corners,std::array<uint32_t,3>{0,0,1}));
    assert(!CoversOriginalFullscreenRectList(corners,std::array<uint32_t,3>{0,1,4}));
    assert(!CoversOriginalFullscreenRectList(corners,std::array<uint32_t,6>{0,1,2,1,2,3}));
  }
  // All three corners pass the ordinary clip gate, but the synthesized
  // fourth depth would be -1. A bounding box is not an overwrite proof.
  const std::array<RectExport4,3> clipped{{{-1,-1,1,1},{1,-1,0,1},{-1,1,0,1}}};
  const std::array<uint32_t,3> indices{0,1,2};
  assert(IsUnitClipRectInput(clipped,indices));
  assert(!CoversOriginalFullscreenRectList(clipped,indices));
}
