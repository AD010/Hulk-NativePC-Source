#pragma once
#include "../native_port/src/eor_spirv_rectlist_interface.h"
#include <cassert>

inline void TestRectClipAndPackedInterface() {
  using namespace hulk::eor::aot;
  using namespace hulk::eor::gpu::rectlist;
  const auto vertex=[](uint32_t clips) {
    return std::vector<uint32_t>{0x07230203,0x00010000,0,32,0,
      0x0009000f,0,1,0x6e69616d,0,7,8,9,10,
      0x00030016,2,32,0x00040017,3,2,4,0x00040017,11,2,2,
      0x00040015,12,32,0,0x0004002b,12,13,clips,0x0004001c,14,2,13,
      0x00040020,4,3,3,0x00040020,5,3,11,0x00040020,6,3,14,
      0x0004003b,4,7,3,0x0004003b,5,8,3,0x0004003b,5,9,3,0x0004003b,6,10,3,
      0x00040047,7,11,0,0x00040047,8,30,5,0x00040047,9,30,5,
      0x00040047,9,31,2,0x00040047,10,11,3};
  };
  const std::vector<uint32_t> pixel{0x07230203,0x00010000,0,32,0,
    0x0007000f,4,1,0x6e69616d,0,7,8,
    0x00030016,2,32,0x00040017,3,2,2,
    0x00040020,4,1,3,0x0004003b,4,7,1,0x0004003b,4,8,1,
    0x00040047,7,30,5,0x00040047,8,30,5,0x00040047,8,31,2};
  for(uint32_t count=1;count<=8u;++count) {
    const auto vs=vertex(count);
    const SmoothInterface expected{{5,2,0},{5,2,2},{kClipDistanceLocation,count}};
    const auto sig=ResolveRectSmoothInterface(vs,pixel);
    assert(sig==expected);
    assert(ResolveRectVertexOnlyInterface(vs)==SmoothInterface({{kClipDistanceLocation,count}}));
    assert(RectClipDistanceCount(*sig)==count);
    const auto words=BuildSmoothRectangleSpirv(*sig);
    unsigned emits=0,stores=0,clip_decs=0,packed_decs=0,inserts=0,clip_cap=0;
    for(size_t i=5;i<words.size();) {
      const auto n=words[i]>>16u,op=words[i]&65535u;
      assert(n && n<=words.size()-i);
      if(op==17u && words[i+1]==32u)++clip_cap;
      if(op==71u && n==4u && words[i+2]==11u && words[i+3]==3u)++clip_decs;
      if(op==71u && n==4u && words[i+2]==31u && words[i+3]==2u)++packed_decs;
      if(op==82u)++inserts;
      if(op==62u)++stores;
      if(op==218u){assert(stores==4u);stores=0;++emits;}
      i+=n;
    }
    assert(emits==4u && !stores && clip_cap==1u && clip_decs==2u && packed_decs==2u && inserts==count);
    auto overlap=pixel;overlap.back()=1u;
    assert(!ResolveRectSmoothInterface(vs,overlap));
    auto wrong=pixel;wrong.back()=3u;
    assert(!ResolveRectSmoothInterface(vs,wrong));
  }
  assert(!ResolveRectVertexOnlyInterface(vertex(0)));
  assert(!ResolveRectVertexOnlyInterface(vertex(9)));
  assert(!ValidSmoothInterface(SmoothInterface{{5,3,0},{5,2,2}}));
  assert(!ValidSmoothInterface(SmoothInterface{{kClipDistanceLocation,2},{5,2}}));
  assert(!ValidSmoothInterface(SmoothInterface{{kClipDistanceLocation,9}}));
}
