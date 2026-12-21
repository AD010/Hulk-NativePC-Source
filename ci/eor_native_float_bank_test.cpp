#include "../native_port/src/eor_native_shader_constants.h"
#include <cassert>
#include <stdexcept>

using namespace hulk::eor::aot;

int main() {
  std::array<float,kFloatRegisterCount*4> values{};
  std::array<uint64_t,4> finite{1ull | (1ull<<63),1,0,1ull<<63};
  for (size_t i=0;i<values.size();++i) values[i]=float(i);
  VerifiedOriginalFloatLayout layout{};
  layout.stage=Stage::Vertex;
  layout.original_shader_sha256[0]=1;
  layout.original_register_bitmap=finite;
  layout.translated_ubo_float4_count=4;
  layout.original_ucode_register_map_verified=true;
  layout.translated_spirv_float_buffer_layout_verified=true;
  const auto digest=layout.original_shader_sha256;
  const auto packed=PackFloatConstants(values,finite,layout,Stage::Vertex,digest);
  const std::array<unsigned,4> registers{0,63,64,255};
  assert(packed.size()==16);
  for(size_t r=0;r<registers.size();++r)
    for(size_t c=0;c<4;++c) assert(packed[r*4+c]==values[registers[r]*4+c]);
  const auto reject=[&](auto action) {
    bool rejected=false;
    try { action(); } catch(const std::invalid_argument&) { rejected=true; }
    assert(rejected);
  };
  auto missing=finite; missing[3]=0;
  reject([&]{PackFloatConstants(values,missing,layout,Stage::Vertex,digest);});
  reject([&]{PackFloatConstants(values,finite,layout,Stage::Pixel,digest);});
  reject([&]{PackFloatConstants(std::span(values).first(4),finite,layout,Stage::Vertex,digest);});
  reject([&]{PackFloatConstants(values,std::span(finite).first(3),layout,Stage::Vertex,digest);});
}
