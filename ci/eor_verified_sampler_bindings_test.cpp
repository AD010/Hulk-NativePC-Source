#include "../native_port/src/eor_verified_sampler_bindings.h"
#include <cassert>
#include <stdexcept>
#include <vector>
using namespace hulk::eor::gpu;
template <typename F> void Reject(F&& f) {
  bool failed=false;try{f();}catch(const std::invalid_argument&){failed=true;}
  assert(failed);
}
int main() {
  VerifiedEorSampler s;
  s.original_model_hash=0xCAFE;
  s.original_surface_ordinal=3;
  s.original_effect_hash=0x1234;
  s.original_pass_index=1;
  s.original_texture_hash=0xABCDE;
  s.original_fetch_register=5;
  s.stage=OriginalSamplerStage::Pixel;
  s.exact_shader_variable_name="g_Texture0";
  s.original_material_ownership_verified=true;
  s.original_shader_fetch_slot_verified=true;
  s.original_texture_format_and_mips_verified=true;
  ValidateOriginalEorSamplers(std::span(&s,1));
  auto two=s;two.original_texture_hash=0xDECAF;
  two.original_fetch_register=6;two.exact_shader_variable_name="g_Texture1";
  ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,two});
  const auto test=[&](auto mutate) {
    auto bad=s;mutate(bad);
    Reject([&]{ValidateOriginalEorSamplers(std::span(&bad,1));});
  };
  test([](auto& v){v.original_model_hash=0;});
  test([](auto& v){v.original_surface_ordinal=UINT32_MAX;});
  test([](auto& v){v.original_effect_hash=0;});
  test([](auto& v){v.original_pass_index=UINT32_MAX;});
  test([](auto& v){v.original_texture_hash=0;});
  test([](auto& v){v.original_fetch_register=UINT32_MAX;});
  test([](auto& v){v.original_fetch_register=128;});
  test([](auto& v){v.stage=OriginalSamplerStage::Unknown;});
  test([](auto& v){v.exact_shader_variable_name="g_\\unsafe";});
  test([](auto& v){v.exact_shader_variable_name.clear();});
  test([](auto& v){v.original_material_ownership_verified=false;});
  test([](auto& v){v.original_shader_fetch_slot_verified=false;});
  test([](auto& v){v.original_texture_format_and_mips_verified=false;});
  Reject([&]{ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,s});});
  auto bad=s;bad.original_fetch_register=6;
  Reject([&]{ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,bad});});
  bad=s;bad.original_texture_hash=0x1234567;bad.exact_shader_variable_name="g_Alias";
  Reject([&]{ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,bad});});
  bad=two;bad.original_surface_ordinal=4;
  Reject([&]{ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,bad});});
  bad=two;bad.original_effect_hash=0xA;
  Reject([&]{ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,bad});});
  bad=two;bad.original_pass_index=4;
  Reject([&]{ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,bad});});
  ValidateOriginalEorSamplers(std::span<const VerifiedEorSampler>{});
  auto vertex=s;vertex.stage=OriginalSamplerStage::Vertex;
  // Stage namespaces are independent, even for identical names/registers.
  ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{s,vertex});
  // No effect pair exists for a source-authenticated null-PS depth pass.
  auto depth=vertex;
  depth.original_effect_hash=0;depth.original_pass_index=0;
  depth.original_runtime_material=true;depth.original_fetch_register=0;
  depth.exact_shader_variable_name="HulkTexture2D_s0";
  assert(IsOriginalVertexOnlySampler(depth));
  ValidateOriginalEorSamplers(std::span(&depth,1));
  auto invalid_depth=depth;invalid_depth.stage=OriginalSamplerStage::Pixel;
  Reject([&]{ValidateOriginalEorSamplers(std::span(&invalid_depth,1));});
  invalid_depth=depth;invalid_depth.original_runtime_material=false;
  Reject([&]{ValidateOriginalEorSamplers(std::span(&invalid_depth,1));});
  invalid_depth=depth;invalid_depth.original_pass_index=1;
  Reject([&]{ValidateOriginalEorSamplers(std::span(&invalid_depth,1));});
  invalid_depth=depth;invalid_depth.original_fetch_register=4;
  Reject([&]{ValidateOriginalEorSamplers(std::span(&invalid_depth,1));});
  Reject([&]{ValidateOriginalEorSamplers(std::vector<VerifiedEorSampler>{depth,s});});
  depth.original_texture_hash=0;depth.original_resolved_guest_object=7;
  ValidateOriginalEorSamplers(std::span(&depth,1));
  std::vector<VerifiedEorSampler> maximum;
  for(uint32_t i=0;i<128u;++i){
    auto entry=s;entry.original_fetch_register=i;
    entry.exact_shader_variable_name="g_"+std::to_string(i);
    maximum.push_back(entry);
  }
  ValidateOriginalEorSamplers(maximum);
  maximum.push_back(s);Reject([&]{ValidateOriginalEorSamplers(maximum);});
  maximum.pop_back();
  struct Resident {VerifiedEorSampler identity;};
  std::vector<Resident> resident{{two},{s}};
  const std::vector<VerifiedEorSampler> expected{s,two};
  const auto match=[&](const std::vector<VerifiedEorSampler>& a,
      const std::vector<Resident>& b) {
    return ExactOriginalSamplerBijection(std::span<const VerifiedEorSampler>(a),
        std::span<const Resident>(b),[](const Resident& value)->const VerifiedEorSampler& {return value.identity;});
  };
  assert(match(expected,resident));
  resident[0].identity=s;assert(!match(expected,resident));
  resident[0].identity=two;resident[0].identity.original_runtime_material=true;
  assert(!match(expected,resident));
  resident.clear();for(auto i=maximum.rbegin();i!=maximum.rend();++i)resident.push_back({*i});
  assert(match(maximum,resident));
  resident[0].identity.original_resolved_guest_object=7u;assert(!match(maximum,resident));
}
