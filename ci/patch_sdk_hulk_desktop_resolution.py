#!/usr/bin/env python3
"""Use physical Windows display pixels, not a console mode or DPI multiplier."""
from pathlib import Path
import sys

PATH = "src/ui/window_sdl.cpp"
OLD = """  sdl_window_ = SDL_CreateWindow(GetTitle().c_str(), initial_width, initial_height, flags);
"""
NEW = """#if REX_PLATFORM_WIN32
  // HULK/DESKTOP-PIXELS: SDL has initialized its displays before OpenImpl.
  // Do not change the persisted zero pair: it is a desktop-mode policy,
  // not a request for a zero-sized swapchain or the guest video mode.
  const auto configured_w = rex::cvar::Query<int32_t>("window_width");
  const auto configured_h = rex::cvar::Query<int32_t>("window_height");
  SDL_DisplayID display = SDL_GetPrimaryDisplay();
  int count = 0;
  SDL_DisplayID* displays = SDL_GetDisplays(&count);
  if (displays && GetMonitor() > 0 && GetMonitor() <= count)
    display = displays[GetMonitor() - 1];
  SDL_free(displays);
  if (configured_w == 0 && configured_h == 0) {
    const auto* mode = SDL_GetCurrentDisplayMode(display);
    if (!mode || mode->w <= 0 || mode->h <= 0 ||
        !std::isfinite(mode->pixel_density) || mode->pixel_density <= 0.0f) {
      REXLOG_ERROR("[HULK/DESKTOP-PIXELS] Current display mode unavailable");
      return false;
    }
    // SDL's mode dimensions are screen coordinates; pixel_density
    // is not Windows display content/UI scale (e.g. 175% DPI).
    const double physical_w = double(mode->w) * mode->pixel_density;
    const double physical_h = double(mode->h) * mode->pixel_density;
    if (physical_w < 320.0 || physical_h < 200.0 ||
        physical_w > 8192.0 || physical_h > 8192.0) {
      REXLOG_ERROR("[HULK/DESKTOP-PIXELS] Unsupported physical display extent");
      return false;
    }
    initial_width = int(std::lround(physical_w));
    initial_height = int(std::lround(physical_h));
  } else if (configured_w > 0 && configured_h > 0) {
    initial_width = configured_w;
    initial_height = configured_h;
  } else {
    REXLOG_ERROR("[HULK/DESKTOP-PIXELS] Specify both dimensions or 0x0");
    return false;
  }
  if (initial_width < 320 || initial_height < 200 ||
      initial_width > 8192 || initial_height > 8192 ||
      uint64_t(initial_width) * uint64_t(initial_height) > (64ull << 20) ||
      uint64_t(initial_width)*4u < uint64_t(initial_height) ||
      uint64_t(initial_width) > uint64_t(initial_height)*8u) {
    REXLOG_ERROR("[HULK/DESKTOP-PIXELS] Invalid host extent {}x{}", initial_width, initial_height);
    return false;
  }
  REXLOG_INFO("[HULK/DESKTOP-PIXELS] configured={}x{} physical={}x{}", configured_w,
              configured_h, initial_width, initial_height);
#endif
  sdl_window_ = SDL_CreateWindow(GetTitle().c_str(), initial_width, initial_height, flags);
"""
def patch(source: str) -> tuple[str,bool]:
    if source.count(NEW)==1:
        return source,False
    if "HULK/DESKTOP-PIXELS" in source or source.count(OLD)!=1:
        raise ValueError("Unexpected SDL window creation source")
    return source.replace(OLD,NEW,1),True

def main() -> None:
    if len(sys.argv)!=2:
        raise SystemExit("Usage: patch_sdk_hulk_desktop_resolution.py SDK_ROOT")
    path=Path(sys.argv[1])/PATH
    source=path.read_text(encoding="utf-8")
    changed,installed=patch(source)
    assert patch(changed)==(changed,False)
    if installed:
        path.write_text(changed,encoding="utf-8",newline="\n")
    print("Hulk Windows physical desktop resolution:", "installed" if installed else "already installed")

if __name__=="__main__":
    main()
