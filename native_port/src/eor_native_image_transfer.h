#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace hulk::eor::gpu {
// Physical host images and pixel coordinates only. The import layer has
// already decoded the original engine surface and mapped its texel grid.
// No hardware tiles, fetch registers, packet streams or guest addresses.
struct NativeTransferImage {
  uint32_t width=0,height=0,samples=0,format=0;
  constexpr bool operator==(const NativeTransferImage&) const noexcept=default;
};
struct NativeTransferRegion {
  std::array<uint32_t,4> source{}; // left, top, right, bottom
  std::array<uint32_t,2> destination{};
  constexpr bool operator==(const NativeTransferRegion&) const noexcept=default;
};
enum class NativeTransferOp : uint8_t { Copy, Resolve };
struct NativeImageTransfer {
  NativeTransferOp op;
  NativeTransferRegion region;
  bool whole_images;
  // Preserve the physical image descriptors and aspect through submission.
  // A plan for a different allocation shape or aspect is not interchangeable.
  NativeTransferImage source_image,destination_image;
  bool packed_depth;
  constexpr bool operator==(const NativeImageTransfer&) const noexcept=default;
};
constexpr bool ValidNativeTransferImage(NativeTransferImage image) noexcept {
  return image.width && image.height && image.width<=INT32_MAX && image.height<=INT32_MAX &&
      image.format && (image.samples==1u || image.samples==2u || image.samples==4u || image.samples==8u);
}
inline constexpr std::optional<NativeTransferRegion> MakeNativeTransferRegion(
    const std::array<int32_t,4>& src,const std::array<int32_t,2>& dst) noexcept {
  for(auto n:src)if(n<0)return {};
  for(auto n:dst)if(n<0)return {};
  return NativeTransferRegion{{uint32_t(src[0]),uint32_t(src[1]),uint32_t(src[2]),uint32_t(src[3])},
      {uint32_t(dst[0]),uint32_t(dst[1])}};
}
inline constexpr std::optional<NativeImageTransfer> PlanNativeImageTransfer(
    NativeTransferImage src,NativeTransferImage dst,
    const std::optional<NativeTransferRegion>& region,bool packed_depth) noexcept {
  if(!ValidNativeTransferImage(src) || !ValidNativeTransferImage(dst) ||
     src.format!=dst.format || dst.samples!=1u || (packed_depth && src.samples!=1u))return {};
  if(!region && (src.width!=dst.width || src.height!=dst.height))return {};
  const auto r=region.value_or(NativeTransferRegion{{0,0,src.width,src.height},{0,0}});
  const auto& a=r.source;const auto& b=r.destination;
  if(a[0]>=a[2] || a[1]>=a[3] || a[2]>src.width || a[3]>src.height ||
     uint64_t(b[0])+a[2]-a[0]>dst.width || uint64_t(b[1])+a[3]-a[1]>dst.height)return {};
  const bool whole=!a[0] && !a[1] && a[2]==src.width && a[3]==src.height &&
      !b[0] && !b[1] && src.width==dst.width && src.height==dst.height;
  // Vulkan can resolve a color subregion directly. Never resolve unrelated
  // (possibly undefined) samples into a full-image temporary allocation.
  return NativeImageTransfer{src.samples==1u?NativeTransferOp::Copy:NativeTransferOp::Resolve,r,whole,src,dst,packed_depth};
}
} // namespace hulk::eor::gpu
