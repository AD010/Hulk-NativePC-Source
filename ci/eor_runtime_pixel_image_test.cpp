#include "../native_port/src/eor_runtime_pixel_image.h"
#include "../native_port/src/eor_original_retained_texture.h"
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#ifdef __cpuid
#error "Clang cpuid.h macro leaked into Windows intrinsic declarations"
#endif
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

using namespace hulk::eor::xdk;

static void StoreBigEndian(uint32_t value,std::byte* out) {
  out[0]=static_cast<std::byte>(value>>24u);
  out[1]=static_cast<std::byte>(value>>16u);
  out[2]=static_cast<std::byte>(value>>8u);
  out[3]=static_cast<std::byte>(value);
}

int main() {
  // Captured verbatim from incredible_hulk_062.log, frame 3416, slot 0.
  constexpr uint32_t object=0xEB3C5000u;
  const std::array<uint32_t,6> fetch{
      0x810000FEu,0x0B3B6014u,0x000FE07Fu,
      0x00A80D10u,0x00000143u,0x0B3BAA00u};

  // The object header at +0x1c is the six-word descriptor copied by the
  // original SetTexture implementation. Object identity is not inferred
  // from a hash, geometry callsite, or image contents.
  const auto read_header=[&](uint32_t address,std::byte* out,size_t size) {
    if(address!=object+28u || size!=24u)return false;
    for(size_t i=0;i<fetch.size();++i)StoreBigEndian(fetch[i],out+i*4u);
    return true;
  };
  assert(RetainedTextureFetchValid(fetch));
  assert(OriginalTextureObjectHeaderMatchesFetch(object,fetch,read_header));
  auto changed=fetch;
  changed[2]^=1u;
  assert(!OriginalTextureObjectHeaderMatchesFetch(object,changed,read_header));

  const auto layout=DecodeRuntimePixelLayout(fetch);
  assert(layout);
  assert(layout->format==20u); // BC3
  assert(layout->width==128u && layout->height==128u);
  assert(layout->block==4u && layout->bpb==16u);
  assert(layout->tiled && layout->packed_mips);
  assert(layout->mip_max_level==5u);
  assert(layout->address==0x0B3B6000u);
  assert(layout->mip_address==0x0B3BA000u);

  const auto mip_plan=BuildRuntimePixelMipPlan(*layout);
  assert(mip_plan);
  const auto base_bytes=RuntimePixelLevelEnd(*layout);
  assert(base_bytes==16384u);
  assert(mip_plan->lower_source_bytes==34624u);

  // Exercise the real tile/mip decoder with bounded synthetic physical RAM.
  // The callback admits only the two independently decoded physical ranges.
  const auto read_physical=[&](uint32_t address,std::byte* out,size_t size) {
    const bool base=address==layout->address && size==base_bytes;
    const bool lower=address==layout->mip_address && size==mip_plan->lower_source_bytes;
    if(!base && !lower)return false;
    std::memset(out,0,size);
    return true;
  };
  RuntimePixelCaptureFailure failure=RuntimePixelCaptureFailure::InvalidInput;
  const auto image=CaptureRuntimePixelImage(object,fetch,read_physical,16u<<20,
                                             nullptr,&failure);
  assert(image && failure==RuntimePixelCaptureFailure::None);
  assert(image->guest_object==object && image->fetch==fetch);
  assert(image->width==128u && image->height==128u);
  assert(image->row_pitch==512u && image->pixels.size()==16384u);
  assert(image->lower_mips.size()==5u);
  const std::array<uint32_t,5> widths{64u,32u,16u,8u,4u};
  for(size_t i=0;i<widths.size();++i) {
    assert(image->lower_mips[i].width==widths[i]);
    assert(image->lower_mips[i].height==widths[i]);
  }

  // Failure states distinguish malformed fetches from actual guest RAM
  // read failures; callers must reject both rather than bind stale bytes.
  const auto fail_read=[](uint32_t,std::byte*,size_t){return false;};
  const auto unreadable=CaptureRuntimePixelImage(object,fetch,fail_read,16u<<20,
                                                  nullptr,&failure);
  assert(!unreadable);
  assert(failure==RuntimePixelCaptureFailure::BaseReadFailed);
  using ReadPhysical = bool (*)(uint32_t,std::byte*,size_t);
  ReadPhysical null_reader=nullptr;
  const auto missing_reader=CaptureRuntimePixelImage(object,fetch,null_reader,16u<<20,
                                                       nullptr,&failure);
  assert(!missing_reader && failure==RuntimePixelCaptureFailure::InvalidInput);
  auto unsupported=fetch;
  unsupported[3]=0u;
  const auto invalid=CaptureRuntimePixelImage(object,unsupported,read_physical,
                                               16u<<20,nullptr,&failure);
  assert(!invalid);
  assert(failure==RuntimePixelCaptureFailure::UnsupportedFetch);
  return 0;
}
