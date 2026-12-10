// Host pixel-resolution and safe aspect/letterbox preview for Hulk PC.
// No Xbox GPU scaling, ReXGlue or emulator dependencies. This models
// NativeXRenderer's default FIT (no guest camera widening) and is NOT a
// widescreen game-camera patch or proof of lossless post-processing.
#pragma once

#include <array>
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <string>
#include <charconv>
#include <optional>
#include <span>
#include <vector>
#include "native_camera_projection.h"

namespace hulk::display {

struct WindowPreset {
  std::string_view label;
  uint32_t width, height;

  constexpr std::string_view Dimensions() const noexcept {
    return label.substr(0,label.find(' '));
  }
};

inline constexpr std::array<WindowPreset, 18> kWindowPresets = {{
    {"0x0 (Current Windows desktop)", 0, 0},
    {"1024x768 (4:3)", 1024, 768},
    {"1280x720 (16:9)", 1280, 720},
    {"1920x1080 (16:9)", 1920, 1080},
    {"2560x1440 (16:9)", 2560, 1440},
    {"3840x2160 (16:9)", 3840, 2160},
    {"1280x800 (16:10)", 1280, 800},
    {"1920x1200 (16:10)", 1920, 1200},
    {"2560x1600 (16:10)", 2560, 1600},
    {"3440x1440 (ultrawide)", 3440, 1440},
    {"5120x1440 (32:9)", 5120, 1440},
    {"2560x1080 (ultrawide)", 2560, 1080},
    {"7680x4320 (8K 16:9)", 7680, 4320},
    {"3840x1600 (24:10)", 3840, 1600},
    {"5120x2160 (21:9)", 5120, 2160},
    {"1080x1920 (portrait)", 1080, 1920},
    {"1440x2560 (portrait)", 1440, 2560},
    {"1920x1920 (square)", 1920, 1920},
}};

inline bool IsWindowPreset(uint32_t width, uint32_t height) noexcept {
  for (const auto& preset : kWindowPresets)
    if (preset.width == width && preset.height == height) return true;
  return false;
}

// Arbitrary host pixel sizes (including square, portrait, 16:10, 21:9,
 // 32:9 and 8K) are allowed. Guest 1280x720 video mode and native
 // world/screen GPU resources are NEVER resized based on this selection.
 // A bounded physical pixel budget avoids a 16Kx16K allocation bomb.
 // Aspect itself is not an allocation constraint; verified projection,
 // viewport limits and the actual render graph separately gate execution.
inline bool IsSupportedHostSize(uint32_t width,uint32_t height) noexcept {
  return width>=320 && height>=200 &&
         width<=16384 && height<=16384 &&
         uint64_t(width)*height<=uint64_t(64)*1024*1024;
}
struct HostSize {
  uint32_t width=0,height=0;
  bool operator==(const HostSize&) const = default;
};
inline bool IsHostSizeSetting(uint32_t w,uint32_t h) noexcept {
  // The existing window configuration fields accept physical values up
  // to 8192; the separate native GPU raster contract may exceed that.
  return (!w && !h) || (w<=8192u && h<=8192u && IsSupportedHostSize(w,h));
}
inline std::optional<HostSize> ResolveHostSize(HostSize configured,
    HostSize current_desktop) noexcept {
  if(!configured.width && !configured.height)
    return current_desktop.width && current_desktop.height &&
        IsHostSizeSetting(current_desktop.width,current_desktop.height)?
        std::optional<HostSize>{current_desktop}:std::nullopt;
  if(!IsHostSizeSetting(configured.width,configured.height))return {};
  return configured;
}
inline std::optional<HostSize> ParseHostSize(std::string_view value) noexcept {
  const auto split=value.find('x');
  if(split==std::string_view::npos || split==0 || split+1>=value.size())return {};
  HostSize size;
  const auto first=std::from_chars(value.data(),value.data()+split,size.width);
  const auto second=std::from_chars(value.data()+split+1,value.data()+value.size(),size.height);
  if(first.ec!=std::errc{} || first.ptr!=value.data()+split ||
     second.ec!=std::errc{} || second.ptr!=value.data()+value.size() ||
     !IsHostSizeSetting(size.width,size.height))return {};
  return size;
}
inline std::string NextHostDisplayMode(std::span<const HostSize> reported,
    std::string_view current,bool forward) {
  std::vector<HostSize> modes;
  for(const auto mode:reported)
    if(mode.width && mode.height && IsHostSizeSetting(mode.width,mode.height))
      modes.push_back(mode);
  const auto less=[](HostSize a,HostSize b) {
    return a.width<b.width || (a.width==b.width && a.height<b.height);
  };
  std::sort(modes.begin(),modes.end(),less);
  modes.erase(std::unique(modes.begin(),modes.end()),modes.end());
  if(modes.empty())return {};
  modes.insert(modes.begin(),HostSize{0,0}); // automatic desktop choice
  size_t index=forward?0u:modes.size()-1u;
  if(const auto size=ParseHostSize(current)) {
    const auto pos=std::lower_bound(modes.begin(),modes.end(),*size,less);
    const auto i=static_cast<size_t>(pos-modes.begin());
    if(forward)
      index=(i+(pos!=modes.end() && *pos==*size?1u:0u))%modes.size();
    else
      index=(i+modes.size()-1u)%modes.size();
  }
  const auto mode=modes[index];
  return std::to_string(mode.width)+"x"+std::to_string(mode.height);
}
// HULK/NATIVE-3D-PIXELS: a REAL nonuniform host raster target for
// a future validated USA camera-projection hook. Guest EDRAM layout,
// surfaces, memory addresses, tile pitch and physical dimensions are
// never rewritten. The viewport fills all swapchain pixels ONLY when
// the verified main camera compensates x (Hor+) or y (Vert+) focal length.
// Drawing with this raster contract before fixing the camera stretches
// character geometry and is intentionally NOT enabled yet.
struct FullViewResult {
  double scale_x = 0.0, scale_y = 0.0;
  double projection_x_multiplier = 0.0;
  double projection_y_multiplier = 0.0;
  uint32_t host_width = 0, host_height = 0;
  bool valid = false;
};

inline FullViewResult FullScreen3DContract(
    uint32_t output_w, uint32_t output_h,
    uint32_t guest_w = 1280, uint32_t guest_h = 720) noexcept {
  FullViewResult result;
  // This is the INDEPENDENT native renderer, not NativeX/Xenos EDRAM.
  // Small custom windows and 8K output are both legal when within budget.
  if (!IsSupportedHostSize(output_w,output_h) ||
      !guest_w || !guest_h || guest_w>16384 || guest_h>16384)
    return result;
  const auto aspect=camera::ExpandAspectNoCrop(
      static_cast<double>(guest_w)/guest_h,output_w,output_h);
  if(!aspect)return result;
  result.scale_x = static_cast<double>(output_w) / guest_w;
  result.scale_y = static_cast<double>(output_h) / guest_h;
  result.projection_x_multiplier = aspect->clip_x;
  result.projection_y_multiplier = aspect->clip_y;
  result.host_width = output_w;
  result.host_height = output_h;
  result.valid = true;
  return result;
}

struct FitResult {
  uint32_t x = 0, y = 0;
  uint32_t width = 0, height = 0;
  // Host pixels per original guest 1280x720 pixel. The actual pipeline
  // may contain native or reduced intermediate resolves; test separately.
  double scale = 0.0;
  bool has_bars = false;
  bool valid = false;
};

inline FitResult FitOriginalPicture(uint32_t output_w, uint32_t output_h,
                                    uint32_t guest_w = 1280,
                                    uint32_t guest_h = 720) noexcept {
  FitResult r;
  if (output_w < 1 || output_h < 1 || guest_w < 1 || guest_h < 1 ||
      output_w > 16384 || output_h > 16384 ||
      guest_w > 16384 || guest_h > 16384)
    return r;
  // Mirrors native_x_renderer::renderer.cpp's FIT from the physical
  // swapchain, not Xenia's 720p presentation scaling. The guest output
  // dimensions remain fixed to keep render-target/XDK descriptors valid.
  const double horizontal = static_cast<double>(output_w) / guest_w;
  const double vertical = static_cast<double>(output_h) / guest_h;
  // NativeX does not render at less than 1 guest pixel per host pixel.
  // The presentation blit may downscale onto a *smaller* monitor, but
  // the actual 3D draw-target scale remains >= 1.
  const double fit = std::min(horizontal, vertical);
  r.scale = std::max(1.0, fit);
  // Fit the authored UI into physical pixels with exact integer ratios.
  // Multiplying a rounded double by the source extent can lose a pixel
  // even on the limiting axis. Renderer and pointer mapping must agree
  // on the same half-open rectangle on every supported display.
  if(uint64_t(output_w)*guest_h<=uint64_t(output_h)*guest_w) {
    r.width=output_w;
    r.height=static_cast<uint32_t>(uint64_t(output_w)*guest_h/guest_w);
  } else {
    r.width=static_cast<uint32_t>(uint64_t(output_h)*guest_w/guest_h);
    r.height=output_h;
  }
  r.x = (output_w - r.width) / 2;
  r.y = (output_h - r.height) / 2;
  r.has_bars = r.width != output_w || r.height != output_h;
  r.valid = r.width > 0 && r.height > 0;
  return r;
}
// Menu hit testing is tied to a successfully submitted native frame.
// During a resize, before the first Present, or outside the original HUD
// rectangle, no guessed coordinate may activate an original menu row.
inline std::optional<std::array<float,2>> MapPresentedNativeMenuPoint(
    uint64_t presented,HostSize client,int64_t x,int64_t y) noexcept {
  if(!presented || client.width!=(presented>>48u) ||
     client.height!=((presented>>32u)&0xffffu))return {};
  const auto fit=FitOriginalPicture(client.width,client.height,
      uint32_t((presented>>16u)&0xffffu),uint32_t(presented&0xffffu));
  if(!fit.valid || x<int64_t(fit.x) || y<int64_t(fit.y) ||
     x>=int64_t(fit.x)+fit.width || y>=int64_t(fit.y)+fit.height)return {};
  return std::array<float,2>{
      float(double(x-fit.x)/fit.width),float(double(y-fit.y)/fit.height)};
}
}  // namespace hulk::display
