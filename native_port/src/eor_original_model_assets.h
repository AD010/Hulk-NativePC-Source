#pragma once
// Resolve and load genuine EoR Models records from original IND/ARC.
// No Xenos runtime, PM4 commands, altered game bytes, or guessed GPU state.
#include "eor_archive.h"
#include "eor_native_model_types.h"
#include "eor_model_surface_materials.h"
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>
namespace hulk::eor::model {
move loaded model structsclass OriginalModelAssets {
 public:
  static OriginalModelAssets Open(Index index,const std::filesystem::path& archive);
  static OriginalModelAssets Open(const std::filesystem::path& index,
                                  const std::filesystem::path& archive);
  std::optional<LoadedModel> LoadHash(uint32_t hash) const;
  std::optional<LoadedModel> LoadName(std::string_view name) const;
  // Full direct original-game Model -> ALL material surfaces -> indexed
  // texture hashes. Still no claimed vertex/index stream or Vulkan PSO.
  std::optional<LoadedModelWithMaterials> LoadWithMaterialsHash(uint32_t hash) const;
  std::optional<LoadedModelWithMaterials> LoadWithMaterialsName(std::string_view name) const;
  // Direct original Xbox IND/ARC -> all surface descriptors -> validated
  // host-native position/index buffers. No guest PM4 renderer is used.
  std::optional<LoadedNativeGeometry> LoadNativeGeometryHash(uint32_t hash) const;
  std::optional<LoadedNativeGeometry> LoadNativeGeometryName(std::string_view name) const;
  size_t IndexedModelCount() const noexcept;
 private:
  uint32_t LookupNameHash(std::string_view name) const;
  Index index_;
  std::filesystem::path archive_;
};
} // namespace hulk::eor::model
