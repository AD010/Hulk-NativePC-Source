#pragma once
// Versioned PC-native model package. This reader has no dependency on IND/ARC,
// Xenos vertex declarations, ReXGlue, Xenia, or guest runtime services.
#include "eor_native_world_stream.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>
namespace hulk::eor::world {
inline constexpr uint32_t kNativePcModelPackageVersion=1;
inline constexpr uint32_t kNativePcModelPackageHeaderBytes=32;
inline constexpr uint32_t kNativePcModelPackageDirectoryEntryBytes=24;
class NativePcPackageModelSource final : public ModelSource {
 public:
  explicit NativePcPackageModelSource(const std::filesystem::path& package);
  std::optional<model::LoadedNativeGeometry> Load(uint32_t original_hash) override;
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
