#pragma once
#include "../native_port/src/eor_rectlist_post_vs.h"
#include <algorithm>
#include <cassert>
#include <limits>

inline void TestOriginalRectPostVsReference() {
  using namespace hulk::eor::native;
  using Vertex=RectPostVsVertex<2,2>;
  const auto vertex=[](float x,float y) {
    Vertex v{};
    v.position={x,y,x+y+1.f,x-y+10.f};
    v.smooth={RectExport4{x,y,x+y,2.f*x-y},RectExport4{x+3.f,y-4.f,2.f*y,1.f}};
    v.clip={x+y,x-y};
    return v;
  };
  // All permutations of three original post-VS corners, with a known
  // affine result for *every* component including w and clip distances.
  for(int width=1;width<=64;++width)for(int height=1;height<=64;++height) {
    const float w=static_cast<float>(width),h=static_cast<float>(height);
    const std::array<Vertex,4> corners{vertex(0.f,0.f),vertex(w,0.f),vertex(0.f,h),vertex(w,h)};
    for(uint32_t missing=0;missing<4u;++missing) {
      std::array<uint32_t,3> indices{};
      size_t n=0;
      for(uint32_t i=0;i<4u;++i)if(i!=missing)indices[n++]=i;
      do {
        const std::array<Vertex,3> input{corners[indices[0]],corners[indices[1]],corners[indices[2]]};
        const auto strip=CompleteRectPostVsStrip(input);
        assert(strip);
        assert((*strip)[3].position==corners[missing].position);
        assert((*strip)[3].smooth==corners[missing].smooth);
        assert((*strip)[3].clip==corners[missing].clip);
        assert((*strip)[0].position==corners[missing^3u].position);
        // Both strip triangles must have the same orientation, not a
        // doubled exterior edge. (0,1,2), (2,1,3).
        const auto area=[](const Vertex& a,const Vertex& b,const Vertex& c) {
          return (b.position[0]-a.position[0])*(c.position[1]-a.position[1])-
                 (b.position[1]-a.position[1])*(c.position[0]-a.position[0]);
        };
        const float first=area((*strip)[0],(*strip)[1],(*strip)[2]);
        const float second=area((*strip)[2],(*strip)[1],(*strip)[3]);
        assert(first==second && std::abs(first)==w*h);
      } while(std::next_permutation(indices.begin(),indices.end()));
    }
  }
  std::array<RectExport4,3> clip{{{-1,-1,0,1},{1,-1,0,1},{-1,1,0,1}}};
  const std::array<uint32_t,3> clip_indices{0,1,2};
  assert(IsUnitClipRectInput(clip,clip_indices));
  // A nonzero, axis-aligned rectangle can still have equal rounded
  // squared diagonal/side lengths. Keep the stronger coverage proof conservative.
  const std::array<RectExport4,3> thin{{{-1,-1,0,1},{1,-1,0,1},
      {-1,std::nextafter(-1.f,0.f),0,1}}};
  const std::array<RectExport4,3> subnormal{{{0,0,0,1},{1e-20f,0,0,1},{0,1e-20f,0,1}}};
  auto precision_indices=clip_indices;
  do {
    assert(!IsUnitClipRectInput(thin,precision_indices));
    assert(!IsUnitClipRectInput(subnormal,precision_indices));
  } while(std::next_permutation(precision_indices.begin(),precision_indices.end()));
  auto bad_clip=clip;bad_clip[1][3]=2.f;
  assert(!IsUnitClipRectInput(bad_clip,clip_indices));
  bad_clip=clip;bad_clip[1][0]=2.f;
  assert(!IsUnitClipRectInput(bad_clip,clip_indices));
  bad_clip=clip;bad_clip[1]=bad_clip[0];
  assert(!IsUnitClipRectInput(bad_clip,clip_indices));
  assert(!IsUnitClipRectInput(clip,std::array<uint32_t,3>{0,1,3}));
  const std::array<Vertex,3> ordinary{vertex(0.f,0.f),vertex(1.f,0.f),vertex(0.f,1.f)};
  auto invalid=ordinary;
  invalid[0].position[0]=std::numeric_limits<float>::infinity();
  assert(!CompleteRectPostVsStrip(invalid));
  invalid=ordinary;invalid[2].smooth[1][3]=std::numeric_limits<float>::quiet_NaN();
  assert(!CompleteRectPostVsStrip(invalid));
  invalid=ordinary;invalid[1].clip[0]=std::numeric_limits<float>::infinity();
  assert(!CompleteRectPostVsStrip(invalid));
  invalid=ordinary;invalid[1].position[0]=std::numeric_limits<float>::max();
  invalid[1].position[1]=0.5f;
  assert(!CompleteRectPostVsStrip(invalid));
  // Deterministic tie rule in the reference, not hardware certification.
  const std::array<RectExport4,3> tied{{{0,0,0,1},{0,0,0,1},{1,0,0,1}}};
  const auto order=RectPostVsStripOrder(tied);
  assert(order && ((*order)==std::array<uint32_t,3>{1,2,0}));
}
