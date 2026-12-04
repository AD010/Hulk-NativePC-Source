#pragma once
#include "../native_port/src/eor_spirv_rectlist_interface.h"
#include <cassert>
inline void TestRectFlatSample() {
  using namespace hulk::eor::aot;
  using namespace hulk::eor::gpu::rectlist;
  const std::vector<uint32_t> vs{0x07230203,0x00010000,0,32,0,
    0x0007000f,0,1,0x6e69616d,0,7,8,
    0x00030016,2,32,0x00040017,3,2,4,
    0x00040020,4,3,3,0x0004003b,4,7,3,0x0004003b,4,8,3,
    0x00040047,7,11,0,0x00040047,8,30,5};
  const std::vector<uint32_t> ps{0x07230203,0x00010000,0,32,0,
    0x0007000f,4,1,0x6e69616d,0,7,9,
    0x00030016,2,32,0x00040017,3,2,4,0x00020014,10,
    0x00040020,4,1,3,0x00040020,11,1,10,
    0x0004003b,4,7,1,0x0004003b,11,9,1,
    0x00040047,7,30,5,0x00040047,9,11,17,0x00030047,9,14};
  assert(!ResolveRectSmoothInterface(vs,ps));
  assert(ResolveRectSmoothInterface(vs,ps,0,false,true)==SmoothInterface({{5,4}}));
  auto flat=ps;flat.insert(flat.end(),{0x00030047,7,14});
  assert(!ResolveRectSmoothInterface(vs,flat,0,false,true));
  for(uint32_t source:{1u,2u}) {
    auto sig=ResolveRectSmoothInterface(vs,flat,source,false,true);
    assert(sig==SmoothInterface({{5,4,0,source}}));
    auto words=BuildSmoothRectangleSpirv(*sig);
    uint32_t flat_id=0;unsigned emits=0;std::vector<uint32_t> stores;
    for(size_t i=5;i<words.size();) {
      auto n=words[i]>>16,op=words[i]&65535u;assert(n && n<=words.size()-i);
      if(op==71u && n==3u && words[i+2]==14u)flat_id=words[i+1];
      if(op==62u && words[i+1]==flat_id)stores.push_back(words[i+2]);
      if(op==218u)++emits;
      i+=n;
    }
    assert(flat_id && emits==4 && stores.size()==4);
    for(auto value:stores)assert(value==stores.front());
  }
  // Integer varyings may only cross the rasterizer as Flat. Preserve the
  // exact scalar type and reject signed/unsigned or vector-width mismatches.
  const auto integer_varying=[](std::vector<uint32_t> module,uint32_t var,
      uint32_t storage,uint32_t width,uint32_t sign) {
    module.insert(module.end(),{0x00040015u,20,32,sign});
    if(width>1u)module.insert(module.end(),{0x00040017u,21,20,width});
    module.insert(module.end(),{0x00040020u,22,storage,width==1u?20u:21u});
    for(size_t i=5;i<module.size();i+=module[i]>>16u)
      if((module[i]&65535u)==59u && module[i+2]==var)module[i+1]=22;
    return module;
  };
  for(uint32_t sign:{0u,1u})for(uint32_t width=1;width<=4u;++width) {
    const auto v=integer_varying(vs,8,3,width,sign);
    const auto p=integer_varying(flat,7,1,width,sign);
    const auto scalar=sign?RectScalar::SInt:RectScalar::UInt;
    for(uint32_t source:{1u,2u}) {
      const auto sig=ResolveRectSmoothInterface(v,p,source,false,true);
      assert(sig==SmoothInterface({{5,width,0,source,scalar}}));
      assert(!BuildSmoothRectangleSpirv(*sig).empty());
    }
    assert(!ResolveRectSmoothInterface(v,integer_varying(ps,7,1,width,sign),1,false,true));
    assert(!ResolveRectSmoothInterface(v,integer_varying(flat,7,1,width,1u-sign),1,false,true));
    assert(!ResolveRectSmoothInterface(v,ps,1,false,true));
    assert(!ValidSmoothInterface(SmoothInterface{{5,width,0,0,scalar}}));
  }
  auto sample=ps;sample.insert(sample.end(),{0x00030047,7,17});
  assert(!ResolveRectSmoothInterface(vs,sample,0,false,true));
  assert(ResolveRectSmoothInterface(vs,sample,0,true,true)==SmoothInterface({{5,4}}));
  const auto affine=RectDisablePerspectiveInterpolation(ps);
  assert(affine && affine->size()==ps.size()+3u);
  const auto reflected=InspectRectStageInterface(*affine,4u);
  assert(reflected && reflected->front_facing && reflected->perspective_inputs.empty());
  assert(RectDisablePerspectiveInterpolation(*affine)==affine);
  assert(RectDisablePerspectiveInterpolation(flat)==flat);
  assert(InspectRectStageInterface(*RectDisablePerspectiveInterpolation(sample),4u)->sample);
  auto conflict=flat;conflict.insert(conflict.end(),{0x00030047,7,13});
  assert(!RectDisablePerspectiveInterpolation(conflict));
  assert(!ValidSmoothInterface(SmoothInterface{{5,4,0,3}}));
}
