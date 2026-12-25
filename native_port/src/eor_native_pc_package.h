#pragma once
// Optional versioned PC-native model cache used by offline conversion/QA.
// It is not the installed game's canonical model format: the standard
// NativePC provider reads MODELS.ARC records through the original INDEX.IND.
// This cache reader has no dependency on guest runtime services.
#include "eor_native_world_stream.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>
namespace hulk::eor::world {
inline constexpr uint32_t kNativePcModelPackageVersion=1;
inline constexpr uint32_t kNativePcModelPackageHeaderBytes=32;
inline constexpr uint32_t kNativePcModelPackageDirectoryEntryBytes=24;
struct NativePcSurfaceTextureReference {
  uint32_t model_hash=0;
  uint32_t surface_ordinal=0;
  uint32_t texture_hash=0;
  bool operator==(const NativePcSurfaceTextureReference&) const = default;
};

class NativePcPackageModelSource final : public ModelSource {
 public:
  explicit NativePcPackageModelSource(const std::filesystem::path& package);
  std::optional<model::LoadedNativeGeometry> Load(uint32_t original_hash) override;
  // Read only the authenticated HPK surface/texture directory. Geometry
  // payloads are CRC-checked but not expanded; this is used to construct
  // material prefetch hints without reopening the original MODELS.ARC.
  std::vector<NativePcSurfaceTextureReference>
  ReadSurfaceTextureReferences() const;
  size_t IndexedModelCount() const noexcept { return entries_.size(); }
 private:
  struct Entry {
    uint32_t hash=0;
    uint32_t payload_crc32=0;
    uint64_t offset=0;
    uint64_t size=0;
  };
  std::filesystem::path package_;
  std::vector<Entry> entries_;
  uint64_t file_size_=0;
};
} // namespace hulk::eor::world
