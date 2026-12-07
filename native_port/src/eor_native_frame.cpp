#include "eor_native_frame.h"
#include "eor_native_scene_submission.h"
#include "native_resolution.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace hulk::eor::native {
namespace {
void Check(Size v) {
  if (!v.width || !v.height || v.width > 16384 || v.height > 16384)
    throw std::invalid_argument("Invalid host or game viewport size");
}
} // namespace

std::optional<HostRasterWindow> MapOriginalRasterWindow(
    const xdk::OriginalRasterWindow& v, Size guest, Rect dest) noexcept {
  if (!guest.width || !guest.height || guest.width>16384 || guest.height>16384 ||
      !dest.width || !dest.height || uint64_t(dest.left)+dest.width>16384 ||
      uint64_t(dest.top)+dest.height>16384) return std::nullopt;
  // A viewport is a coordinate transform, not a render-target allocation.
  // Original XDK can retain a larger viewport after changing to a smaller
  // RT. Keep that transform; only the fragment/scissor rectangle clips to
  // the target. Clamping width/height would change projection and UVs.
  if (!std::isfinite(v.x) || !std::isfinite(v.y) ||
      !std::isfinite(v.width) || !std::isfinite(v.height) ||
      !(v.width>=0 && v.height>=0 && v.min_depth>=0 && v.min_depth<=1 &&
        v.max_depth>=0 && v.max_depth<=1))return std::nullopt;
  const double sx=double(dest.width)/guest.width, sy=double(dest.height)/guest.height;
  const double x=dest.left+v.x*sx,y=dest.top+v.y*sy,w=v.width*sx,h=v.height*sy;
  // Use bounded floating point transforms in the platform-independent
  // planner; actual Vulkan dimensions/bounds are checked against the
  // physical device before submitting ANY part of the original frame.
  constexpr double max_coordinate=2147483647.0;
  if(std::abs(x)>max_coordinate || std::abs(y)>max_coordinate ||
     w>max_coordinate || h>max_coordinate ||
     std::abs(x+w)>max_coordinate || std::abs(y+h)>max_coordinate)return {};
  HostRasterWindow out{float(x),float(y),float(w),float(h),v.min_depth,v.max_depth,{}};
  // Source EoR viewports may have fractional edges (especially 2D text).
  // Truncating x/width separately can clip the left edge of a glyph or
  // lose the final column. Intersect the original signed XDK scissor in
  // guest space first, then round at the actual PHYSICAL host pixel centres.
  // Intersect with the actual source attachment before applying the
  // original signed scissor. A fully off-target viewport has zero coverage,
  // even though its transform is preserved for the original vertex work.
  double x0=std::clamp(double(v.x),0.0,double(guest.width));
  double y0=std::clamp(double(v.y),0.0,double(guest.height));
  double x1=std::clamp(double(v.x)+v.width,x0,double(guest.width));
  double y1=std::clamp(double(v.y)+v.height,y0,double(guest.height));
  if (v.scissor_enabled) {
    x0=std::clamp(double(v.scissor[0]),x0,x1);
    y0=std::clamp(double(v.scissor[1]),y0,y1);
    x1=std::clamp(double(v.scissor[2]),x0,x1);
    y1=std::clamp(double(v.scissor[3]),y0,y1);
  }
  const auto edge=[](double original,uint32_t src,uint32_t dst) {
    // First host pixel whose centre falls on or after this source edge.
    // Exact integer edges match the historical round-to-nearest mapping.
    return uint32_t(std::clamp(
        std::ceil(original*double(dst)/src-0.5),0.0,double(dst)));
  };
  const uint32_t left=edge(x0,guest.width,dest.width);
  const uint32_t top=edge(y0,guest.height,dest.height);
  out.scissor={dest.left+left,dest.top+top,
               edge(x1,guest.width,dest.width)-left,
               edge(y1,guest.height,dest.height)-top};
  if (v.width==0 || v.height==0) {
    // Vulkan requires nonzero viewport extent. The proven empty scissor
    // still executes the draw and covers zero fragments.
    out.x=float(dest.left); out.y=float(dest.top);
    out.width=float(dest.width); out.height=float(dest.height);
  }
  return out;
}

FrameGeometry PlanFrame(const FrameSetup& s) {
  Check(s.backbuffer);
  Check(s.original_guest);
  // A user-selected output is a native host pixel count. Enforce the same
  // safe device budget in the renderer as in the F10 settings writer, so
  // 8K/portrait/ultrawide all work without accepting impossible 16K^2 RTs.
  if(!display::IsSupportedHostSize(
        s.backbuffer.width,s.backbuffer.height))
    throw std::invalid_argument("Unsupported native host output dimensions");
  if (s.samples != 1 && s.samples != 2 && s.samples != 4 && s.samples != 8)
    throw std::invalid_argument("Unsupported native MSAA sample count");
  // The independent renderer always creates a full-host-resolution scene.
  // It must not letterbox the 16:9 Xbox image inside a 16:10/ultrawide host,
  // nor stretch the camera without the verified original USA projection ABI.
  // Same-as-source aspect needs no camera rewrite; every other aspect does.
  const bool wide = s.projection_hook_verified;
  const bool source_aspect_matches =
      uint64_t(s.backbuffer.width) * s.original_guest.height ==
      uint64_t(s.backbuffer.height) * s.original_guest.width;
  const Size world = s.backbuffer;
  const Rect rect{0, 0, world.width, world.height};
  uint32_t samples = s.samples;
  if (s.max_scene_color_samples) {
    const uint64_t pixels = uint64_t(world.width) * world.height;
    while (samples > 1 && pixels > s.max_scene_color_samples / samples)
      samples /= 2;
  }
  // A non-source aspect cannot become a deliverable native frame until
  // its source-proven USA camera matrices and screen-space passes are ready.
  // No 720p scaling, fake FOV, cropping or black-bar fallback.
  const bool draw_path_ready =
      s.engine_draw_hook_verified && s.offline_shader_cache_verified &&
      (wide || source_aspect_matches);
  return {world, s.backbuffer, rect, samples, wide, draw_path_ready,
          s.original_guest};
}

void ValidateNativeSceneGeometry(const FrameGeometry& frame) {
  Check(frame.world);
  Check(frame.backbuffer);
  Check(frame.original_guest);
  if(!display::IsSupportedHostSize(
         frame.backbuffer.width,frame.backbuffer.height) ||
     uint64_t(frame.world.width)*frame.world.height>
          uint64_t(64)*1024*1024)
    throw std::invalid_argument("Unsafe native EoR viewport pixel budget");
  if (!frame.direct_engine_path_ready)
    throw std::logic_error("Native EoR draw and shader path not verified");
  if (frame.samples != 1 && frame.samples != 2 &&
      frame.samples != 4 && frame.samples != 8)
    throw std::invalid_argument("Unsupported native MSAA sample count");
  if (!HasFullNativeCompositePixels(
          frame.world, frame.composite, frame.backbuffer))
    throw std::invalid_argument("Native EoR must fill the entire host viewport");
  if (!frame.widescreen_camera &&
      uint64_t(frame.backbuffer.width) * frame.original_guest.height !=
      uint64_t(frame.backbuffer.height) * frame.original_guest.width)
    throw std::invalid_argument("Unverified USA camera aspect conversion");
}
void ValidateNativeIndexedDraws(std::span<const IndexedDraw> draws) {
  // HULK/EOR-PREFLIGHT: validate the ENTIRE command batch before beginning
  // a host GPU scene. Previously, a bad draw late in a frame threw AFTER
  // BeginScene and earlier draws, leaving a partially submitted render pass
  // that could appear as flicker or poison the following frame.
  for (const auto& draw : draws) {
    if (!draw.vertex_buffer || !draw.index_buffer || !draw.vertex_shader ||
        (draw.original_vertex_only ? (draw.pixel_shader || !draw.source_frame) : !draw.pixel_shader) || !draw.index_count ||
        uint64_t(draw.first_index) + draw.index_count > UINT32_MAX)
      throw std::invalid_argument("Incomplete actual EoR geometry/shader submission");
  }
}
void ReplayNativeScene(const FrameGeometry& frame,
                       std::span<const IndexedDraw> draws, Backend& backend) {
  ValidateNativeSceneGeometry(frame);
  if(draws.empty() && !backend.HasVerifiedClearOnlyScene())
    throw std::logic_error("No real EoR draw or verified Clear-only timeline captured");
  ValidateNativeIndexedDraws(draws);
  // Keep the complete-frame preflight above. The native execution itself
  // is now an explicit open scene with ordered recording and a separate
  // terminal operation; a segment boundary must not reopen attachments.
  NativeSceneSubmission<FrameGeometry,IndexedDraw,Backend> scene(frame,backend);
  scene.Begin();
  scene.Append(0,draws);
  scene.Finish(draws.size());
}
} // namespace hulk::eor::native
