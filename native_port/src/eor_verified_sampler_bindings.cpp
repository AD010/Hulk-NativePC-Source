#include "eor_verified_sampler_bindings.h"
#include <cstddef>
#include <array>
#include <bitset>
#include <stdexcept>
namespace hulk::eor::gpu {
void ValidateOriginalEorSamplers(std::span<const VerifiedEorSampler> slots) {
  if(slots.size()>kMaxOriginalEorSamplers)
    throw std::invalid_argument("Excess original EoR shader samplers");
  // The original sampler census is bounded; keep validation on the stack
  // rather than copying strings into two allocating trees for each Draw.
  std::array<std::bitset<128>,2> used_fetches{};
  std::array<std::array<std::string_view,kMaxOriginalEorSamplers>,2> used_names{};
  std::array<size_t,2> name_counts{};
  uint32_t model=0,surface=UINT32_MAX,effect=0,pass=UINT32_MAX;
  bool runtime=false;
  for(const auto& slot:slots) {
    if(!slot.original_model_hash ||
       slot.original_surface_ordinal==UINT32_MAX ||
       (!slot.original_effect_hash && !IsOriginalVertexOnlySampler(slot)) ||
       slot.original_pass_index==UINT32_MAX ||
       (unsigned(bool(slot.original_texture_hash))+unsigned(bool(slot.original_resolved_guest_object))+
        unsigned(bool(slot.original_runtime_texture_guest_object))!=1u) ||
       (slot.original_runtime_texture_guest_object &&
        (!slot.original_runtime_material || slot.stage!=OriginalSamplerStage::Pixel)) ||
       (slot.original_resolved_guest_object && slot.stage!=OriginalSamplerStage::Pixel &&
        !IsOriginalScalarVertexTexture(slot)) ||
       slot.original_fetch_register==UINT32_MAX ||
       slot.original_fetch_register>=128 ||
       (slot.stage!=OriginalSamplerStage::Vertex &&
        slot.stage!=OriginalSamplerStage::Pixel) ||
       slot.exact_shader_variable_name.empty() ||
       slot.exact_shader_variable_name.size()>128 ||
       !slot.original_material_ownership_verified ||
       !slot.original_shader_fetch_slot_verified ||
       !slot.original_texture_format_and_mips_verified)
      throw std::invalid_argument("EoR original shader/material/sampler identity unproven");
    for(unsigned char c:slot.exact_shader_variable_name)
      if(c<0x21 || c>0x7e || c=='/' || c=='\\')
        throw std::invalid_argument("Unsafe original EoR shader variable name");
    if(!model) {
      model=slot.original_model_hash;
      runtime=slot.original_runtime_material;
      surface=slot.original_surface_ordinal;
      effect=slot.original_effect_hash;
      pass=slot.original_pass_index;
    } else if(runtime!=slot.original_runtime_material || model!=slot.original_model_hash ||
              surface!=slot.original_surface_ordinal ||
              effect!=slot.original_effect_hash ||
              pass!=slot.original_pass_index) {
      throw std::invalid_argument("Mixed original EoR Draw sampler ownership");
    }
    const size_t stage=slot.stage==OriginalSamplerStage::Vertex?0u:1u;
    if(used_fetches[stage][slot.original_fetch_register])
      throw std::invalid_argument("Ambiguous original EoR fetch/host shader sampler slot");
    for(size_t i=0;i<name_counts[stage];++i)
      if(used_names[stage][i]==slot.exact_shader_variable_name)
        throw std::invalid_argument("Ambiguous original EoR fetch/host shader sampler slot");
    used_fetches[stage].set(slot.original_fetch_register);
    used_names[stage][name_counts[stage]++]=slot.exact_shader_variable_name;
  }
}
} // namespace hulk::eor::gpu
