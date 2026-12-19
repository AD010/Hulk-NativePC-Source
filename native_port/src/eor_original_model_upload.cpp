#include "eor_original_model_upload.h"
#include <stdexcept>
#include <utility>
namespace hulk::eor::model {
UploadedOriginalModel UploadOriginalModel(
    LoadedNativeGeometry&& source,NativeMeshUploadBackend& backend,
    std::span<const std::vector<VerifiedAttributeLayout>> original_slots) {
  const bool native_package=source.model.native_pc_package_payload;
  const size_t source_size=native_package ? source.model.original_source_size :
                                             source.model.bytes.size();
  if (source.model.source.platform!=Platform::Xbox360 ||
      source.model.source.model_name.empty() ||
      source.original_surfaces.size()!=source.model.source.surface_records ||
      source.decoded_meshes.empty() || !source_size ||
      (native_package && !source.model.bytes.empty()) ||
      (!native_package && source.model.bytes.empty()))
    throw std::invalid_argument("Unverified original EoR model/package identity");
  for(const auto& mesh:source.decoded_meshes)
    if(mesh.native_pc_package_payload!=native_package)
      throw std::invalid_argument("Mixed native PC and raw Xbox mesh payloads");
  for(size_t i=0;i<source.original_surfaces.size();++i) {
    const auto& s=source.original_surfaces[i];
    if(s.ordinal!=i || s.original_material_name.empty() ||
       s.material_data_offset>=source_size)
      throw std::invalid_argument("Original EoR surface candidate metadata invalid");
    for(const auto& ref:s.indexed_texture_references)
      if(!ref.original_texture_hash || ref.original_resource.hash!=ref.original_texture_hash ||
         !ref.original_resource.size || ref.original_resource.reserved)
        throw std::invalid_argument("Original EoR indexed texture candidate inconsistent");
  }
  // The genuine original model embeds an exact vertex declaration for
  // every mesh. Decode its normal/tangent/UV/color/skin input bytes BEFORE
  // GPU allocation, rather than uploading XYZ-only and then rejecting
  // every original textured world shader for missing Vulkan vertex slots.
  std::vector<std::vector<VerifiedAttributeLayout>> decoded_layouts;
  if(native_package) {
    if(!original_slots.empty())
      throw std::invalid_argument("Native PC package may not use Xbox source layouts");
  } else {
    if(original_slots.empty()) {
      decoded_layouts.reserve(source.decoded_meshes.size());
      for(const auto& mesh:source.decoded_meshes)
        decoded_layouts.push_back(DecodeOriginalXboxAttributeLayouts(mesh));
      original_slots=decoded_layouts;
    }
  }
  // The PC package carries predecoded, host-endian float/int vertex lanes.
  // Only the offline converter invokes the Xbox declaration decoder; runtime
  // upload has no need to inspect or upload the original packed vertex bytes.
  auto uploaded=native_package ?
      UploadNativeIndexedMeshes(source.decoded_meshes,backend) :
      UploadNativeIndexedMeshes(source.decoded_meshes,backend,original_slots,
          OriginalXboxArchiveFloatPolicy::PreserveIeeeSpecialValues);
  return {source.model.original_resource_hash,
          std::move(source.model.source),
          std::move(source.original_surfaces),
          std::move(uploaded)};
}
} // namespace hulk::eor::model
