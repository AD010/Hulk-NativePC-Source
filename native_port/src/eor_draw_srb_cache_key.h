#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace hulk::eor::gpu {

// Complete structural identity of one immutable sampled image/sampler binding.
// Pointer identity is included alongside source ownership and all XDK fetch
// words so cache hits cannot cross texture uploads, mip chains or SRVs.
struct OriginalDrawSrbSamplerKey {
  uint32_t texture_hash=0;
  uint32_t fetch_register=0;
  uint32_t runtime_texture_guest_object=0;
  uint32_t uploaded_texture_hash=0;
  uint32_t uploaded_runtime_texture_guest_object=0;
  uint32_t uploaded_mip_levels=0;
  uint8_t stage=0;
  uint8_t view_kind=0;
  uint8_t required_view_kind=0;
  uint8_t flags=0;
  uint8_t ownership_flags=0;
  int32_t world_anisotropy=-1;
  std::string variable;
  std::array<uint32_t,6> fetch{};
  std::uintptr_t uploaded_owner=0;
  std::uintptr_t uploaded_srv=0;
  std::uintptr_t pc_prompt_view=0;

  friend bool operator<(const OriginalDrawSrbSamplerKey& a,
                        const OriginalDrawSrbSamplerKey& b) noexcept {
    return std::tie(a.texture_hash,a.fetch_register,a.runtime_texture_guest_object,
                    a.uploaded_texture_hash,a.uploaded_runtime_texture_guest_object,
                    a.uploaded_mip_levels,a.stage,a.view_kind,a.required_view_kind,
                    a.flags,a.ownership_flags,a.world_anisotropy,a.variable,a.fetch,
                    a.uploaded_owner,a.uploaded_srv,a.pc_prompt_view) <
           std::tie(b.texture_hash,b.fetch_register,b.runtime_texture_guest_object,
                    b.uploaded_texture_hash,b.uploaded_runtime_texture_guest_object,
                    b.uploaded_mip_levels,b.stage,b.view_kind,b.required_view_kind,
                    b.flags,b.ownership_flags,b.world_anisotropy,b.variable,b.fetch,
                    b.uploaded_owner,b.uploaded_srv,b.pc_prompt_view);
  }
};

struct OriginalDrawSrbCacheKey {
  // Exact PSO identity is required: SRBs are owned by one IPipelineState.
  std::uintptr_t pipeline_owner=0;
  // MaterialKey and optional full XDK fixed-state variant.
  std::array<uint64_t,9> material{};
  bool has_variant=false;
  std::array<uint32_t,20> variant{};
  std::vector<OriginalDrawSrbSamplerKey> samplers;

  friend bool operator<(const OriginalDrawSrbCacheKey& a,
                        const OriginalDrawSrbCacheKey& b) noexcept {
    return std::tie(a.pipeline_owner,a.material,a.has_variant,a.variant,a.samplers) <
           std::tie(b.pipeline_owner,b.material,b.has_variant,b.variant,b.samplers);
  }
};

} // namespace hulk::eor::gpu
