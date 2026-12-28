#include "eor_native_pc_texture_package.h"

#include "eor_native_dds_export.h"
#include "eor_original_texture_assets.h"
#include "eor_original_texture_gpu_layout.h"
#include "eor_original_texture_mip_ranges.h"

#include <array>
#include <span>
#include <stdexcept>
#include <utility>

namespace hulk::eor::textures {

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

} // namespace hulk::eor::textures
