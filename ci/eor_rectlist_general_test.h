#pragma once
#include "../native_port/src/eor_rectlist_post_vs.h"
#include <cassert>

inline void TestGeneralRectList() {
  using namespace hulk::eor::native;
  const std::array<uint32_t,6> grouped{0,1,2,2,3,4};
  assert(ValidOriginalRectListIndices(5,grouped));
  assert(!ValidOriginalRectListIndices(4,grouped));
  assert(!ValidOriginalRectListIndices(5,std::span(grouped).first(5)));
  assert(!ValidOriginalRectListIndices(5,{}));
  // Axis-aligned cases include previously rejected precision ties.
  for(const auto& corners:std::array<std::array<RectExport4,4>,4>{{
      {{{-1,-1,0,1},{1,-1,0,1},{-1,std::nextafter(-1.f,0.f),0,1},{1,std::nextafter(-1.f,0.f),0,1}}},
      {{{0,0,0,1},{1e-20f,0,0,1},{0,1e-20f,0,1},{1e-20f,1e-20f,0,1}}},
      {{{-3,-2,-1,2},{4,-2,2,3},{-3,5,4,4},{4,5,7,5}}},
      {{{0,0,0,1},{2,2,1,2},{-2,2,2,3},{0,4,3,4}}}
  }})for(uint32_t missing=0;missing<4u;++missing) {
    std::array<uint32_t,3> indices{};size_t n=0;
    for(uint32_t i=0;i<4u;++i)if(i!=missing)indices[n++]=i;
    do {
      std::array<RectPostVsVertex<1>,3> input{};
      for(size_t i=0;i<3u;++i) {
        input[i].position=corners[indices[i]];
        // Affine varying data, not copied from positions.
        const auto k=indices[i];
        input[i].smooth[0]={float(k&1u),float(k>>1u),float(k),1.f};
      }
      const auto strip=CompleteRectPostVsStrip(input);
      assert(strip && (*strip)[0].position==corners[missing^3u]);
      assert((*strip)[3].position==corners[missing]);
      const RectExport4 expected{float(missing&1u),float(missing>>1u),float(missing),1.f};
      assert((*strip)[3].smooth[0]==expected);
    } while(std::next_permutation(indices.begin(),indices.end()));
  }
  // A general, non-rectangle triangle still follows the reference rule.
  const std::array<RectExport4,3> arbitrary{{{0,0,0,1},{3,1,0,1},{0,2,0,1}}};
  const auto order=RectPostVsStripOrder(arbitrary);
  assert(order && (*order==std::array<uint32_t,3>{2,0,1}));
}
