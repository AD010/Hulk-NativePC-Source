#pragma once
#include "../native_port/src/eor_spirv_rectlist_interface.h"
#include "../native_port/src/eor_rectlist_position_spirv.h"
#include "eor_spirv_source_metadata_test.h"
#include <cassert>

inline void TestRectSmoothSpirvBuilder() {
  using namespace hulk::eor::gpu::rectlist;
  using namespace hulk::eor::aot;
  const SmoothInterface sig{{0,4},{3,2},{9,1},{11,3}};
  const auto words=BuildSmoothRectangleSpirv(sig);
  assert(words.front()==0x07230203u && words.size()==896u);
  VerifyEngineSpirvSourceMetadata(words);
  VerifyEngineSpirvSourceMetadata(BuildSmoothRectangleSpirv({}));
  VerifyEngineSpirvSourceMetadata(kPositionOnly);
  unsigned emitted=0,ends=0,variables=0,stores=0;
  for(size_t i=5;i<words.size();) {
    const auto count=words[i]>>16u,op=words[i]&65535u;
    assert(count && count<=words.size()-i);
    if(op==218u){assert(stores==5u);++emitted;stores=0;}
    if(op==219u)++ends;
    if(op==59u)++variables;
    if(op==62u)++stores;
    i+=count;
  }
  assert(emitted==4u && ends==1u && variables==10u && stores==0u);
  assert(!ValidSmoothInterface(SmoothInterface{{3,4},{3,1}}));
  assert(!ValidSmoothInterface(SmoothInterface{{3,0}}));
  assert(!ValidSmoothInterface(SmoothInterface{{32,1}}));
  assert(!ValidSmoothInterface(SmoothInterface{{4,4},{3,4}}));
  bool rejected=false;
  try {(void)BuildSmoothRectangleSpirv(SmoothInterface{{0,5}});}
  catch(const std::invalid_argument&) {rejected=true;}
  assert(rejected);
  // Interface-only fixtures; not executable game shaders.
  const std::vector<uint32_t> vs{
    0x07230203,0x00010000,0,32,0,
    0x0007000f,0,1,0x6e69616d,0,7,8,
    0x00030016,2,32,0x00040017,3,2,4,
    0x00040020,4,3,3,0x0004003b,4,7,3,0x0004003b,4,8,3,
    0x00040047,7,11,0,0x00040047,8,30,5};
  const std::vector<uint32_t> ps{
    0x07230203,0x00010000,0,32,0,
    0x0006000f,4,1,0x6e69616d,0,7,
    0x00030016,2,32,0x00040017,3,2,4,
    0x00040020,4,1,3,0x0004003b,4,7,1,
    0x00040047,7,30,5};
  const auto good=ResolveRectSmoothInterface(vs,ps);
  assert(good && *good==SmoothInterface({{5,4}}));
  auto bad=ps;bad.back()=6;assert(!ResolveRectSmoothInterface(vs,bad));
  bad=ps;bad.insert(bad.end(),{0x00030047,7,14});assert(!ResolveRectSmoothInterface(vs,bad));
  bad=ps;bad.insert(bad.end(),{0x00040047,7,31,2});assert(!ResolveRectSmoothInterface(vs,bad));
  bad=ps;bad[17]=2;assert(!ResolveRectSmoothInterface(vs,bad));
  bad=vs;bad[12]=0;assert(!ResolveRectSmoothInterface(bad,ps));
}
