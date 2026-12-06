#include "eor_diligent_backend_keys.h"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>
namespace hulk::eor::gpu {
using backend_detail::MaterialKey;
using backend_detail::PassKey;
std::vector<NativeEorPassResources> AcquireVerifiedNativeMaterialPasses(
    std::span<const VerifiedNativeMaterialPass> verified,
    DiligentOriginalTextureResidency& residency) {
  if(verified.empty())
    throw std::invalid_argument("No original source-proven EoR material passes");
  std::set<MaterialKey> keys;
  // Validate every material/pass owner BEFORE the first original GPU image
  // allocation; never replace a missing Texture with a synthetic SRV.
  for(const auto& p:verified) {
    const auto& pass=p.original_pipeline;
    if(!p.original_model_hash || p.original_surface_ordinal==UINT32_MAX ||
       (pass.original_vertex_only ? (pass.original_effect_hash || pass.original_pass_index!=0 ||
                                     !std::all_of(p.original_images.begin(),p.original_images.end(),[](const auto& image) {
                                       return IsOriginalVertexOnlySampler(image.original_binding);
                                     })) :
                                    (!pass.original_effect_hash || pass.original_pass_index==UINT32_MAX)) ||
       !pass.material_pass_verified || !pass.original_render_state_verified ||
       !pass.original_host_vertex_layout_verified ||
       !keys.insert(PassKey(p.original_model_hash,p.original_surface_ordinal,pass)).second)
      throw std::invalid_argument("Ambiguous or unverified original EoR material pass");
    std::vector<VerifiedEorSampler> identifiers;
    identifiers.reserve(p.original_images.size());
    for(const auto& image:p.original_images) {
      const auto& owner=image.original_binding;
      if(owner.original_runtime_material!=pass.original_runtime_draw_verified ||
         owner.original_model_hash!=p.original_model_hash ||
         owner.original_surface_ordinal!=p.original_surface_ordinal ||
         owner.original_effect_hash!=pass.original_effect_hash ||
         owner.original_pass_index!=pass.original_pass_index ||
         image.source_proven_color_space==OriginalTextureColorSpace::Unknown)
        throw std::invalid_argument("Original EoR texture has wrong surface/PSO owner");
      identifiers.push_back(owner);
    }
    ValidateOriginalEorSamplers(identifiers);
  }
  std::vector<NativeEorPassResources> ready;
  ready.reserve(verified.size());
  for(const auto& p:verified) {
    NativeEorPassResources gpu;
    gpu.original_model_hash=p.original_model_hash;
    gpu.original_surface_ordinal=p.original_surface_ordinal;
    gpu.pipeline=p.original_pipeline;
    // This loads original pinned-USA TexStreams mips directly into resident
    // Diligent/Vulkan SRVs. Each descriptor retains ownership across cache
    // eviction and through the caller's GPU completion fence.
    gpu.original_textures=residency.BindMaterial(p.original_images);
    ready.push_back(std::move(gpu));
  }
  return ready;
}
std::vector<NativeEorDrawBuffers> PositionOnlyDrawBuffersFromOriginalModels(
    std::span<const model::UploadedOriginalModel* const> residents) {
  if(residents.empty())
    throw std::invalid_argument("No original Xbox EoR resident models");
  std::set<uint32_t> unique_models;
  std::set<uint64_t> unique_positions;
  std::vector<NativeEorDrawBuffers> result;
  for(const auto* resident_model:residents) {
    if(!resident_model || !resident_model->original_resource_hash ||
       resident_model->original_identity.platform!=model::Platform::Xbox360 ||
       !unique_models.insert(resident_model->original_resource_hash).second)
      throw std::invalid_argument("Ambiguous original EoR model residency");
    for(const auto& mesh:resident_model->meshes.meshes()) {
      if(!mesh.position_buffer || !mesh.index_buffer ||
         !mesh.original_vertex_stream_buffer ||
         mesh.original_vertex_stride<12 || mesh.vertex_count<3 ||
         !mesh.index_count || mesh.index_count%3 ||
         !unique_positions.insert(mesh.position_buffer).second)
        throw std::invalid_argument("Incomplete original EoR GPU mesh allocation");
      NativeEorDrawBuffers draw;
      draw.position_handle=mesh.position_buffer;
      draw.index_handle=mesh.index_buffer;
      draw.vertex_count=mesh.vertex_count;
      draw.index_count=mesh.index_count;
      draw.host_vertex_slots={mesh.position_buffer};
      for(const uint64_t slot:mesh.decoded_attribute_buffers) {
        if(!slot)throw std::invalid_argument("Original mesh decoded attribute not resident");
        draw.host_vertex_slots.push_back(slot);
      }
      draw.original_model_hash=resident_model->original_resource_hash;
      draw.original_mesh_header_offset=mesh.original_header_offset;
      result.push_back(std::move(draw));
    }
  }
  if(result.empty())
    throw std::invalid_argument("No indexed Xbox source geometry resident");
  return result;
}
} // namespace hulk::eor::gpu
