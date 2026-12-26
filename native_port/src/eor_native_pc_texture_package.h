#pragma once
// Host-only reader for the converted PC DDS texture package. No Xbox INDEX,
// ARC, TexStreams, guest memory or Xenos decoder is linked by this API.
#include <cstddef>
#include <cstdint>
#include <filesystem>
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
inline constexpr uint32_t kNativePcTexturePackageVersion=1;
inline constexpr uint32_t kNativePcTexturePackageHeaderBytes=32;
inline constexpr uint32_t kNativePcTexturePackageDirectoryEntryBytes=24;
class NativePcTexturePackage final {
 public:
  explicit NativePcTexturePackage(const std::filesystem::path& package);
  std::optional<NativePcDdsImage> Load(uint32_t original_texture_hash) const;
  bool Contains(uint32_t original_texture_hash) const noexcept;
  size_t IndexedTextureCount() const noexcept{return entries_.size();}
 private:
  struct Entry {uint32_t hash=0,crc32=0;uint64_t offset=0,size=0;};
  std::filesystem::path package_;
  std::vector<Entry> entries_;
  uint64_t file_size_=0;
};
} // namespace hulk::eor::textures
