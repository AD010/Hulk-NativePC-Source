#pragma once
// Optional host-only reader for a converted PC DDS texture cache. The
// installed game's canonical source remains INDEX.IND + TEXTURES.ARC +
// TEXSTREAMS.ARC; this cache is for offline conversion/QA only.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>
namespace hulk::eor::textures {
struct NativePcDdsSubresource {
  uint32_t face=0,level=0,width=0,height=0,row_pitch_bytes=0;
  uint64_t offset=0,size=0; // offset within complete DDS file bytes
};
struct NativePcDdsImage {
  uint32_t hash=0,dxgi_format=0,width=0,height=0,mip_levels=0,face_count=0;
  std::vector<std::byte> bytes;
  std::vector<NativePcDdsSubresource> subresources; // face-major, then mip
};
NativePcDdsImage DecodeNativePcDds(uint32_t hash,std::vector<std::byte> bytes);

// Source boundary consumed by Vulkan residency. Implementations return only
// fully decoded, host-native DDS subresources; archive/Xenos source layouts
// never cross this interface.
class NativePcTextureSource {
 public:
  virtual ~NativePcTextureSource() noexcept=default;
  virtual std::optional<NativePcDdsImage> Load(uint32_t original_texture_hash) const=0;
  virtual bool Contains(uint32_t original_texture_hash) const noexcept=0;
  virtual size_t IndexedTextureCount() const noexcept=0;
};
struct OriginalTexture;
std::unique_ptr<NativePcTextureSource> OpenNativePcTextureSource(
    const std::filesystem::path& install_root);
std::vector<std::byte> EncodeOriginalTextureAsNativeDds(const OriginalTexture& original);

inline constexpr uint32_t kNativePcTexturePackageVersion=1;
inline constexpr uint32_t kNativePcTexturePackageHeaderBytes=32;
inline constexpr uint32_t kNativePcTexturePackageDirectoryEntryBytes=24;
class NativePcTexturePackage final : public NativePcTextureSource {
 public:
  explicit NativePcTexturePackage(const std::filesystem::path& package);
  ~NativePcTexturePackage() noexcept override=default;
  std::optional<NativePcDdsImage> Load(uint32_t original_texture_hash) const override;
  bool Contains(uint32_t original_texture_hash) const noexcept override;
  size_t IndexedTextureCount() const noexcept override{return entries_.size();}
 private:
  struct Entry {uint32_t hash=0,crc32=0;uint64_t offset=0,size=0;};
  std::filesystem::path package_;
  std::vector<Entry> entries_;
  uint64_t file_size_=0;
};
} // namespace hulk::eor::textures
