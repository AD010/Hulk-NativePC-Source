#pragma once
// Archive-independent model payload types shared by the offline source
// decoder and the native Windows PC package runtime. No Index or ARC API.
#include "eor_model_resource.h"
#include "eor_native_mesh_geometry.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace hulk::eor::model {
struct NativeIndexedResource {
  uint32_t hash=0;
  uint32_t offset=0;
  uint32_t size=0;
  uint32_t reserved=0;
};
struct TextureReferenceCandidate {
  uint32_t original_texture_hash=0;
  uint32_t offset_from_surface_data=0;
  NativeIndexedResource original_resource{};
};
struct SurfaceMaterials {
  uint32_t ordinal=0;
  std::string original_material_name;
  uint32_t material_flags=0;
  size_t material_data_offset=0;
  std::vector<TextureReferenceCandidate> indexed_texture_references;
};
struct LoadedModel {
  uint32_t original_resource_hash=0;
  Identity source;
  std::vector<std::byte> bytes; // Empty for normalized PC package payloads.
  bool name_hash_matches=false;
  size_t original_source_size=0; // source provenance only, not runtime archive I/O
  bool native_pc_package_payload=false;
};
struct LoadedModelWithMaterials {
  LoadedModel model;
  std::vector<SurfaceMaterials> surfaces;
};
struct LoadedNativeGeometry {
  LoadedModel model;
  std::vector<SurfaceMaterials> original_surfaces;
  std::vector<NativeIndexedMesh> decoded_meshes;
  // Source arrays remain independent; no mesh->material pass assignment is guessed.
};
} // namespace hulk::eor::model
