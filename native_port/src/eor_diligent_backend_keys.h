#pragma once
#include "eor_diligent_aot_backend.h"
#include <array>
#include <tuple>
#include <utility>
namespace hulk::eor::gpu::backend_detail {
using MaterialKey=std::tuple<uint32_t,uint32_t,uint32_t,uint32_t,bool,bool,uint32_t,uint64_t,bool>;
using PipelineVariantKey=std::pair<MaterialKey,std::array<uint32_t,20>>;
inline MaterialKey PassKey(uint32_t model,uint32_t surface,const VerifiedOriginalGraphicsPass& pass) {
  return {model,surface,pass.original_effect_hash,pass.original_pass_index,pass.original_depth_unbound,pass.original_runtime_draw_verified,pass.original_color_owner,pass.original_runtime_frame,pass.original_depth20e4_mode!=Depth20e4Mode::None};
}
inline MaterialKey PassKey(const NativeEorPassResources& owner) {
  return PassKey(owner.original_model_hash,owner.original_surface_ordinal,owner.pipeline);
}
} // namespace hulk::eor::gpu::backend_detail
