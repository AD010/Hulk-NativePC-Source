#include "eor_native_pc_texture_package.h"

#include "eor_native_dds_export.h"
#include "eor_native_archive_source.h"
#include "eor_original_texture_assets.h"
#include "eor_original_texture_gpu_layout.h"
#include "eor_original_texture_mip_ranges.h"

#include <array>
#include <filesystem>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>

namespace hulk::eor::textures {
namespace {
class OriginalTextureArchiveSource final : public NativePcTextureSource {
 public:
  OriginalTextureArchiveSource(
      const hulk::eor::source::TextureArchivePaths& paths,
      std::unique_ptr<NativePcTextureSource> fallback)
      : assets_(OriginalXboxTextureAssets::OpenPinnedUsa(
            paths.index,paths.textures,paths.streams)),
        fallback_(std::move(fallback)) {
    if(!assets_.IndexedTextureCount())
      throw std::invalid_argument("Original USA texture index is empty");
  }

  std::optional<NativePcDdsImage> Load(uint32_t hash) const override {
    if(!hash)return std::nullopt;
    try {
      if(auto original=assets_.LoadHash(hash)) {
        auto dds=EncodeOriginalTextureAsNativeDds(*original);
        return DecodeNativePcDds(hash,std::move(dds));
      }
    } catch(const std::exception&) {
      // A separate complete HPK record is an acceptable fallback for a
      // source texture whose complete mip/format proof is not present.
      if(!fallback_)throw;
    }
    return fallback_?fallback_->Load(hash):std::nullopt;
  }

  bool Contains(uint32_t hash) const noexcept override {
    return assets_.ContainsHash(hash) || (fallback_ && fallback_->Contains(hash));
  }
  size_t IndexedTextureCount() const noexcept override {
    return assets_.IndexedTextureCount();
  }

 private:
  OriginalXboxTextureAssets assets_;
  std::unique_ptr<NativePcTextureSource> fallback_;
};
} // namespace

std::vector<std::byte> EncodeOriginalTextureAsNativeDds(
    const OriginalTexture& image) {
  if(!image.hash || !image.pinned_usa_index || !image.original_inline_section)
    throw std::invalid_argument("Missing authenticated original USA texture layout");

  if(image.verified_cube) {
    const auto proof=DecodeOriginalStandaloneCube(
        image.original_bytes,image.hash,*image.original_inline_section);
    if(!proof || image.original_stream)
      throw std::invalid_argument("Unsupported or inconsistent original USA cube layout");
    std::array<PreparedHostImage,6> faces;
    for(size_t i=0;i<faces.size();++i)
      faces[i]=PrepareExplicitOriginalMips(
          proof->format,std::span(&proof->faces[i],1),image.original_bytes,{});
    auto bytes=EncodeNativeDds(faces);
    (void)DecodeNativePcDds(image.hash,bytes);
    return bytes;
  }

  if(!image.verified_gpu_mips || !image.original_mip_plan ||
     !image.original_mip_plan->absolute_source_offsets_proven)
    throw std::invalid_argument("Original USA texture has no complete verified mip chain");
  const auto& proof=*image.verified_gpu_mips;
  ValidateOriginalMipPayloadRanges(
      image.original_bytes,image.original_stream_bytes,
      *image.original_inline_section,*image.original_mip_plan,
      proof.format,proof.layouts);
  auto prepared=PrepareExplicitOriginalMips(
      proof.format,proof.layouts,image.original_bytes,image.original_stream_bytes);
  auto bytes=EncodeNativeDds(std::span(&prepared,1));
  (void)DecodeNativePcDds(image.hash,bytes);
  return bytes;
}

std::unique_ptr<NativePcTextureSource> OpenNativePcTextureSource(
    const std::filesystem::path& install_root) {
  if(install_root.empty() || !std::filesystem::is_directory(install_root))
    throw std::invalid_argument("NativePC texture install root is unavailable");

  if(const auto paths=hulk::eor::source::FindTextureArchives(install_root)) {
    std::unique_ptr<NativePcTextureSource> fallback;
    const auto package=install_root/"textures.hpk";
    if(std::filesystem::is_regular_file(package))
      fallback=std::make_unique<NativePcTexturePackage>(package);
    return std::make_unique<OriginalTextureArchiveSource>(*paths,std::move(fallback));
  }
  return std::make_unique<NativePcTexturePackage>(install_root/"textures.hpk");
}
} // namespace hulk::eor::textures
