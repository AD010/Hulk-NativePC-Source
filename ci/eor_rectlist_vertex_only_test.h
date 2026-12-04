#pragma once
#include "../native_port/src/eor_spirv_rectlist_interface.h"
#include <cassert>

inline void TestRectVertexOnlyAndInterpolation() {
  using namespace hulk::eor::aot;
  using namespace hulk::eor::gpu::rectlist;
  // Interface fixtures only. The real VS/PS modules remain unmodified.
  const std::vector<uint32_t> vs{
    0x07230203,0x00010000,0,32,0,
    0x0008000f,0,1,0x6e69616d,0,7,8,9,
    0x00030016,2,32,0x00040017,3,2,4,
    0x00040020,4,3,3,0x00040020,5,3,2,
    0x0004003b,4,7,3,0x0004003b,4,8,3,0x0004003b,5,9,3,
    0x00040047,7,11,0,0x00040047,8,30,5,0x00040047,9,11,1};
  const std::vector<uint32_t> ps{
    0x07230203,0x00010000,0,32,0,
    0x0006000f,4,1,0x6e69616d,0,7,
    0x00030016,2,32,0x00040017,3,2,4,
    0x00040020,4,1,3,0x0004003b,4,7,1,
    0x00040047,7,30,5};
  const auto depth=ResolveRectVertexOnlyInterface(vs);
  assert(depth && depth->empty());
  const auto baseline=ResolveRectSmoothInterface(vs,ps);
  assert(baseline && *baseline==SmoothInterface({{5,4}}));
  for(uint32_t qualifier:{13u,16u}) {
    auto decorated=ps;decorated.insert(decorated.end(),{0x00030047,7,qualifier});
    assert(ResolveRectSmoothInterface(vs,decorated)==baseline);
    decorated=vs;decorated.insert(decorated.end(),{0x00030047,8,qualifier});
    assert(ResolveRectVertexOnlyInterface(decorated)==depth);
  }
  auto combined=ps;combined.insert(combined.end(),{0x00030047,7,13,0x00030047,7,16});
  assert(ResolveRectSmoothInterface(vs,combined)==baseline);
  for(uint32_t qualifier:{14u,17u}) {
    auto bad=ps;bad.insert(bad.end(),{0x00030047,7,qualifier});
    assert(!ResolveRectSmoothInterface(vs,bad));
  }
  auto bad=vs;bad.back()=3u; // ClipDistance cannot be silently discarded.
  assert(!ResolveRectVertexOnlyInterface(bad));
  bad=vs;bad.insert(bad.end(),{0x00030047,9,13});
  assert(!ResolveRectVertexOnlyInterface(bad));
  assert(!ResolveRectVertexOnlyInterface(ps));
  assert(!ResolveRectVertexOnlyInterface(std::span(vs).first(vs.size()-1u)));
}
