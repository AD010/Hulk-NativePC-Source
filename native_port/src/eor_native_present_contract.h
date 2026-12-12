#pragma once
// Genuine physical-pixel EoR Vulkan presentation contract. Both Vulkan
// implementations and host-only regression tests use the same safety gate.
// The policy never accepts a 720p upscale, MSAA surface, cross-format
// blit or an unverified sampling-feedback path as an independent frame.
#include <cstdint>

namespace hulk::eor::native {
struct Size { uint32_t width = 0, height = 0; };
struct Rect { uint32_t left = 0, top = 0, width = 0, height = 0; };

// A native EoR frame must reach the host swapchain at its REAL scene
// pixel density. The original 1280x720 guest surface cannot silently
// become a 2560x1440/2560x1600 host scene through a blit or stretch.
// Exact pixel-copy verification is separate from the production requirement
// that the entire host viewport be native 3D pixels (no letterbox fallback).
constexpr bool HasExactNativeCompositePixels(
    Size source, Rect destination, Size host) noexcept {
  return source.width && source.height &&
         source.width == destination.width &&
         source.height == destination.height &&
         host.width && host.height &&
         uint64_t(destination.left) + destination.width <= host.width &&
         uint64_t(destination.top) + destination.height <= host.height;
}

// Only full-viewport, one-source-pixel-per-host-pixel frames may reach
// the independent Hulk presentation path. A valid smaller rectangle is
// diagnostic geometry, NOT a deliverable native Windows render mode.
constexpr bool HasFullNativeCompositePixels(
    Size source, Rect destination, Size host) noexcept {
  return HasExactNativeCompositePixels(source,destination,host) &&
         destination.left==0 && destination.top==0 &&
         destination.width==host.width &&
         destination.height==host.height;
}

} // namespace hulk::eor::native

namespace hulk::eor::gpu {
enum class NativeColorPresentPath : uint8_t {
  Reject, AlreadyBackbuffer, ExactCopy, ColorConvert, XenosGammaEncode
};
struct NativeColorSurface {
  uint32_t width=0, height=0, format=0, view_format=0;
  uint32_t sample_count=0, array_size=0, mip_levels=0;
  bool shader_resource=false, render_target=false;
  uint32_t first_mip=0, view_mips=1, first_slice=0, view_slices=1;
};
constexpr NativeColorPresentPath SelectNativeColorPresentPath(
    const NativeColorSurface& src,const NativeColorSurface& dst,
    bool same_texture,bool native_eight_bit_color_compatible=false,
    bool native_xenos_gamma16_to_eight_bit_compatible=false) noexcept {
  if(!src.width || !src.height || !src.format || !src.view_format ||
     !dst.format || !dst.view_format ||
     src.width!=dst.width || src.height!=dst.height ||
     src.sample_count!=1 || dst.sample_count!=1 ||
     src.array_size!=1 || dst.array_size!=1 ||
     src.mip_levels!=1 || dst.mip_levels!=1 ||
     src.first_mip || dst.first_mip || src.view_mips!=1 || dst.view_mips!=1 ||
     src.first_slice || dst.first_slice || src.view_slices!=1 || dst.view_slices!=1 ||
     !dst.render_target)
    return NativeColorPresentPath::Reject;
  const bool exact=src.format==dst.format &&
                   src.view_format==dst.view_format;
  if(same_texture)
    // An SRV of the exact same completed physical image is also valid.
    // The destination RTV proves render-target ownership. No self-copy.
    return exact && (src.render_target || src.shader_resource)?
        NativeColorPresentPath::AlreadyBackbuffer:
        NativeColorPresentPath::Reject;
  if(!src.shader_resource)return NativeColorPresentPath::Reject;
  if(exact)return NativeColorPresentPath::ExactCopy;
  // The caller must PROVE both formats are linear 8-bit UNORM color.
  // No guessed HDR tonemapping, sRGB conversion, sample resolve or
  // incompatible VkImage copy disguised as native EoR output.
  if(native_eight_bit_color_compatible)return NativeColorPresentPath::ColorConvert;
  return native_xenos_gamma16_to_eight_bit_compatible?
      NativeColorPresentPath::XenosGammaEncode:NativeColorPresentPath::Reject;
}
} // namespace hulk::eor::gpu
