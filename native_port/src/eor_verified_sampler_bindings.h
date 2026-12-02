#pragma once
// Proven original Xbox 360 EoR material -> Xenos sampler -> shader variable
// contract. It does not discover resource slots or invent a shader ABI.
#include <cstdint>
#include <bitset>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
namespace hulk::eor::gpu {
enum class OriginalSamplerStage : uint8_t {
  Unknown=0, Vertex=1, Pixel=2
};
struct VerifiedEorSampler {
  uint32_t original_model_hash=0;
  uint32_t original_surface_ordinal=UINT32_MAX;
  uint32_t original_effect_hash=0;
  uint32_t original_pass_index=UINT32_MAX;
  uint32_t original_texture_hash=0;
  uint32_t original_fetch_register=UINT32_MAX;
  OriginalSamplerStage stage=OriginalSamplerStage::Unknown;
  std::string exact_shader_variable_name; // verified shader reflection name
  bool original_material_ownership_verified=false;
  bool original_shader_fetch_slot_verified=false;
  bool original_texture_format_and_mips_verified=false;
  // A source Resolve produces a new runtime image, not a MODELS.ARC or
  // TEXTURES.ARC resource hash. Exactly one of these two identities is set.
  uint32_t original_resolved_guest_object=0;
  bool original_runtime_material=false;
  // A CPU-produced texture captured at this exact Draw has no ARC hash
  // and is not an intermediate Resolve. Its owner is a third disjoint ID.
  uint32_t original_runtime_texture_guest_object=0;
  bool operator==(const VerifiedEorSampler&) const = default;
};
inline constexpr size_t kMaxOriginalEorSamplers=128;
// Exact one-to-one correspondence. Compare every identity field without
// allocating a tree node per sampler in either preflight or live Draw.
template<class Resident,class Identity>
bool ExactOriginalSamplerBijection(std::span<const VerifiedEorSampler> expected,
    std::span<const Resident> resident,Identity identity) {
  if(expected.size()!=resident.size() || expected.size()>kMaxOriginalEorSamplers)return false;
  std::bitset<kMaxOriginalEorSamplers> matched;
  for(const auto& slot:expected) {
    size_t unique=resident.size();
    for(size_t i=0;i<resident.size();++i)
      if(slot==identity(resident[i])) {
        if(unique!=resident.size())return false;
        unique=i;
      }
    if(unique==resident.size() || matched[unique])return false;
    matched.set(unique);
  }
  return matched.count()==resident.size();
}
inline bool IsOriginalScalarVertexTexture(const VerifiedEorSampler& slot) noexcept {
  constexpr std::string_view names[]={"HulkTexture2D_s0","HulkTexture2D_s1",
                                      "HulkTexture2D_s2","HulkTexture2D_s3"};
  return slot.stage==OriginalSamplerStage::Vertex && slot.original_fetch_register<4u &&
      slot.exact_shader_variable_name==names[slot.original_fetch_register];
}
// A genuine null-PS depth/stencil Draw has no ShaderEffect pair. It
// uses the runtime device/ordinal namespace with effect=0 and pass=0.
// Only exact, independently witnessed scalar VS images may use it.
inline bool IsOriginalVertexOnlySampler(const VerifiedEorSampler& slot) noexcept {
  return slot.original_runtime_material && !slot.original_effect_hash &&
      slot.original_pass_index==0u && IsOriginalScalarVertexTexture(slot);
}
// Rejects incomplete/ambiguous original texture ownership before touching GPU.
// These explicit evidentiary flags must originate in a real EoR runtime/Shader
// reflection capture. They are NEVER inferred from nearby model hashes.
void ValidateOriginalEorSamplers(std::span<const VerifiedEorSampler> slots);
} // namespace hulk::eor::gpu
