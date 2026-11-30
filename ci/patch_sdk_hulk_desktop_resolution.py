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
FULLSCREEN_OLD = "  const SDL_DisplayID display = SDL_GetDisplayForWindow(sdl_window_);\n  int32_t width = 0;\n  int32_t height = 0;\n  if (!rex::graphics::video_mode_util::TryGetResolutionPresetFromCVar(width, height) ||\n      width <= 0 || height <= 0) {\n    const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);\n    if (!desktop) {\n      REXLOG_WARN(\"No desktop mode for display {}: staying borderless\", uint32_t(display));\n      SDL_SetWindowFullscreenMode(sdl_window_, nullptr);\n      return;\n    }\n    width = desktop->w;\n    height = desktop->h;\n  }\n\n  SDL_DisplayMode mode = {};\n  if (!SDL_GetClosestFullscreenDisplayMode(display, width, height, 0.0f, true, &mode)) {\n    REXLOG_WARN(\"Display {} has no mode near {}x{}: staying borderless\", uint32_t(display), width,\n                height);\n    SDL_SetWindowFullscreenMode(sdl_window_, nullptr);\n    return;\n  }\n  if (!SDL_SetWindowFullscreenMode(sdl_window_, &mode)) {\n    REXLOG_WARN(\"SDL_SetWindowFullscreenMode({}x{}) failed: {}\", mode.w, mode.h, SDL_GetError());\n    return;\n  }\n  REXLOG_INFO(\"Exclusive fullscreen mode {}x{} @ {:.3g}Hz on display {}\", mode.w, mode.h,\n              mode.refresh_rate, uint32_t(display));"
FULLSCREEN_NEW = "#if REX_PLATFORM_WIN32\n  // HULK/PHYSICAL-FULLSCREEN: host window dimensions are the only\n  // resolution policy. Never derive the display mode from guest video.\n  const SDL_DisplayID display = SDL_GetDisplayForWindow(sdl_window_);\n  const auto width = rex::cvar::Query<int32_t>(\"window_width\");\n  const auto height = rex::cvar::Query<int32_t>(\"window_height\");\n  const auto* desktop = SDL_GetDesktopDisplayMode(display);\n  const auto matches = [](const SDL_DisplayMode* mode, int32_t w, int32_t h) {\n    return mode && mode->w > 0 && mode->h > 0 &&\n        std::isfinite(mode->pixel_density) && mode->pixel_density > 0.0f &&\n        std::lround(double(mode->w)*mode->pixel_density)==w &&\n        std::lround(double(mode->h)*mode->pixel_density)==h;\n  };\n  // Automatic means desktop, not an arbitrary exclusive mode.\n  if (width == 0 && height == 0) {\n    SDL_SetWindowFullscreenMode(sdl_window_, nullptr);\n    return;\n  }\n  int count = 0;\n  SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &count);\n  const SDL_DisplayMode* selected = nullptr;\n  for (int i = 0; modes && i < count; ++i) {\n    const auto* mode = modes[i];\n    if (!matches(mode, width, height)) continue;\n    // Prefer the desktop refresh when available, otherwise SDL's first\n    // matching mode (SDL sorts its list by refresh rate).\n    if (!selected || (desktop && mode->refresh_rate == desktop->refresh_rate))\n      selected = mode;\n    if (desktop && selected->refresh_rate == desktop->refresh_rate) break;\n  }\n  const bool applied = selected && SDL_SetWindowFullscreenMode(sdl_window_, selected);\n  SDL_free(modes);\n  if (!applied) {\n    REXLOG_WARN(\"[HULK/PHYSICAL-FULLSCREEN] {}x{} unavailable; using desktop borderless\", width, height);\n    SDL_SetWindowFullscreenMode(sdl_window_, nullptr);\n  } else {\n    REXLOG_INFO(\"[HULK/PHYSICAL-FULLSCREEN] exact physical mode {}x{}\", width, height);\n  }\n#else\n  const SDL_DisplayID display = SDL_GetDisplayForWindow(sdl_window_);\n  int32_t width = 0;\n  int32_t height = 0;\n  if (!rex::graphics::video_mode_util::TryGetResolutionPresetFromCVar(width, height) ||\n      width <= 0 || height <= 0) {\n    const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);\n    if (!desktop) {\n      REXLOG_WARN(\"No desktop mode for display {}: staying borderless\", uint32_t(display));\n      SDL_SetWindowFullscreenMode(sdl_window_, nullptr);\n      return;\n    }\n    width = desktop->w;\n    height = desktop->h;\n  }\n\n  SDL_DisplayMode mode = {};\n  if (!SDL_GetClosestFullscreenDisplayMode(display, width, height, 0.0f, true, &mode)) {\n    REXLOG_WARN(\"Display {} has no mode near {}x{}: staying borderless\", uint32_t(display), width,\n                height);\n    SDL_SetWindowFullscreenMode(sdl_window_, nullptr);\n    return;\n  }\n  if (!SDL_SetWindowFullscreenMode(sdl_window_, &mode)) {\n    REXLOG_WARN(\"SDL_SetWindowFullscreenMode({}x{}) failed: {}\", mode.w, mode.h, SDL_GetError());\n    return;\n  }\n  REXLOG_INFO(\"Exclusive fullscreen mode {}x{} @ {:.3g}Hz on display {}\", mode.w, mode.h,\n              mode.refresh_rate, uint32_t(display));\n#endif"

def patch(source: str) -> tuple[str,bool]:
    if source.count(NEW)==1 and source.count(FULLSCREEN_NEW)==1:
        return source,False
    if ("HULK/DESKTOP-PIXELS" in source or "HULK/PHYSICAL-FULLSCREEN" in source
            or source.count(OLD)!=1 or source.count(FULLSCREEN_OLD)!=1):
        raise ValueError("Unexpected SDL window creation/fullscreen source")
    return source.replace(OLD,NEW,1).replace(FULLSCREEN_OLD,FULLSCREEN_NEW,1),True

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
