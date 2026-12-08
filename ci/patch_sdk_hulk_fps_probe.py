#!/usr/bin/env python3
"""Install only the functional VdSwap frame cap into the retail SDK.

Keep the reviewed pacing algorithm byte-for-byte. Migrate the old exact
probe+limiter patch in cached SDK sources without retaining diagnostic code.
Reject partial, duplicated or unknown prior transformations.
"""
from __future__ import annotations

import pathlib
import sys

INCLUDE_ANCHOR = "#include <atomic>\n"
CVAR_ANCHOR = "void VdSwap_entry(mapped_void buffer_ptr,"
PATCH_MARKER = "HULK_FRAME_PROBE_V1"
CVAR = '''// HULK_FRAME_PROBE_V1: reads true guest swaps, not driver FPS estimates.
REXCVAR_DEFINE_BOOL(hulk_frame_probe, false, "Hulk/Diagnostics",
                    "Log one-second XDK VdSwap frequency; no FPS manipulation");
// HULK/GUEST-FPS-CAP: the game executable owns the cvar declaration.
// The SDK's kernel module only reads the shared registry, never defines it.
'''
FPS_PACER = '''  // HULK/GUEST-FPS-CAP: actual guest submission pacing. This does not
  // change the Xbox virtual clock or its physics timestep. If the PPC game
  // submits only at 30Hz, setting 60 or 120 won't synthesize new frames.
  {
    using Clock = std::chrono::steady_clock;
    const int32_t fps_limit = std::clamp(rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap"), 0, 240);
    static std::mutex limiter_mutex;
    static Clock::time_point next_submit{};
    static int32_t previous_limit = -1;
    std::unique_lock<std::mutex> guard(limiter_mutex);
    if (!fps_limit) {
      previous_limit = 0;
      next_submit = Clock::time_point{};
    } else {
      const auto interval = std::chrono::duration_cast<Clock::duration>(
          std::chrono::duration<double>(1.0 / double(fps_limit)));
      const auto now = Clock::now();
      if (previous_limit != fps_limit ||
          next_submit.time_since_epoch().count() == 0 ||
          now > next_submit + interval * 2) {
        next_submit = now;
      }
      if (next_submit > now) std::this_thread::sleep_until(next_submit);
      // Keep the wall-clock phase when the OS wakes slightly late.
      // A missed whole interval resets the deadline; never emit catch-up
      // bursts after stalls, Alt-Tab, or a paused game thread.
      const auto submitted = Clock::now();
      next_submit += interval;
      if (next_submit <= submitted) next_submit = submitted + interval;
      previous_limit = fps_limit;
    }
  }
'''
PRELUDE = '''  // HULK_FRAME_PROBE_V1: wall-clock XDK swap count. The VdSwap export is the
  // common game/guest-to-GPU boundary, independent from host presentation.
  if (REXCVAR_GET(hulk_frame_probe)) {
    using Clock = std::chrono::steady_clock;
    static std::mutex probe_mutex;
    static Clock::time_point last = Clock::now();
    static uint32_t swaps = 0;
    std::lock_guard<std::mutex> lock(probe_mutex);
    const auto now = Clock::now();
    ++swaps;
    const auto span = std::chrono::duration<double>(now - last).count();
    if (span >= 1.0) {
      REXKRNL_INFO("[HULK/FPS] VdSwap rate={:.2f}/s, total={} in {:.3f}s",
                   double(swaps) / span, swaps, span);
      swaps = 0;
      last = now;
    }
  }
'''

def patch_sdk(root: pathlib.Path) -> None:
    path = root / "src/kernel/xboxkrnl/xboxkrnl_video.cpp"
    original = path.read_text(encoding="utf-8-sig")
    marker = "  // All of these parameters are REQUIRED.\n"
    pacing_tokens = (
        'rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap")',
        "std::this_thread::sleep_until(next_submit)",
    )
    if PATCH_MARKER in original or FPS_PACER in original or any(
            token in original for token in pacing_tokens):
        if original.count(FPS_PACER) != 1 or any(
                original.count(token) != 1 for token in pacing_tokens):
            raise ValueError("Partial or duplicated Hulk VdSwap pacing patch")
        if PATCH_MARKER in original:
            if original.count(CVAR) != 1 or original.count(PRELUDE) != 1:
                raise ValueError("Partial or duplicated Hulk VdSwap diagnostic patch")
            updated = original.replace(CVAR, "").replace(PRELUDE, "")
        else:
            updated = original
        if (PATCH_MARKER in updated or "hulk_frame_probe" in updated
                or '[HULK/FPS] VdSwap rate=' in updated):
            raise ValueError("Retired VdSwap diagnostics remain")
    else:
        if any(original.count(anchor) != 1 for anchor in (
                INCLUDE_ANCHOR, CVAR_ANCHOR, marker)):
            raise ValueError("Unexpected SDK VdSwap source; no patch performed")
        updated = original.replace(INCLUDE_ANCHOR,
            '#include <chrono>\n#include <mutex>\n#include <thread>\n' + INCLUDE_ANCHOR, 1)
        updated = updated.replace(marker, FPS_PACER + marker, 1)
    if updated != original:
        path.write_text(updated, encoding="utf-8", newline="\n")
    print("Hulk VdSwap: functional frame cap only; diagnostic probe excluded")

# Exact pinned SDK XE_SWAP pacing block. Preserve its counter, observer,
# and legacy host renderer behavior. The native EoR path already owns
# submission pacing at VdSwap; the sync-only worker must not pace it again.
CP_SWAP_PACER = "  // gpu_guest_fps_limit: hold the command processor after a guest\n  // frame so the next one isn't swapped before 1/limit s has passed. The game's\n  // render thread then waits for the ring buffer and the whole game runs at\n  // that rate, as with a slower GPU; the vblank keeps its 60 Hz. Only the\n  // command processor thread gets here.\n  static uint64_t fps_limit_next_swap = 0;\n  if (int32_t fps_limit = REXCVAR_GET(gpu_guest_fps_limit); fps_limit > 0) {\n    uint64_t frequency = rex::chrono::Clock::QueryHostTickFrequency();\n    uint64_t interval = frequency / uint64_t(fps_limit);\n    uint64_t now = rex::chrono::Clock::QueryHostTickCount();\n    if (fps_limit_next_swap && now < fps_limit_next_swap) {\n      rex::thread::PreciseSleep(\n          std::chrono::microseconds((fps_limit_next_swap - now) * 1000000 / frequency));\n      now = rex::chrono::Clock::QueryHostTickCount();\n    }\n    // Keep the cadence unless this frame came more than an interval late.\n    if (fps_limit_next_swap && now < fps_limit_next_swap + interval) {\n      fps_limit_next_swap += interval;\n    } else {\n      fps_limit_next_swap = now + interval;\n    }\n  } else {\n    fps_limit_next_swap = 0;\n  }\n"
CP_NATIVE_SWAP_PACER = CP_SWAP_PACER.replace(
    "if (int32_t fps_limit = REXCVAR_GET(gpu_guest_fps_limit); fps_limit > 0)",
    "if (int32_t fps_limit = REXCVAR_GET(gpu_guest_fps_limit); host_rendering() && fps_limit > 0)",
)

def patch_native_sync_swap_pacing(root: pathlib.Path) -> None:
    path = root / "src/graphics/command_processor.cpp"
    original = path.read_text(encoding="utf-8-sig")
    if original.count(CP_NATIVE_SWAP_PACER) == 1 and CP_SWAP_PACER not in original:
        return
    if original.count(CP_SWAP_PACER) != 1 or CP_NATIVE_SWAP_PACER in original:
        raise ValueError("Unexpected SDK command processor swap pacing")
    updated = original.replace(CP_SWAP_PACER, CP_NATIVE_SWAP_PACER, 1)
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> int:
    if len(sys.argv) != 2:
        print("Usage: patch_sdk_hulk_fps_probe.py SDK_ROOT", file=sys.stderr)
        return 2
    try:
        patch_sdk(pathlib.Path(sys.argv[1]))
        return 0
    except (OSError, ValueError) as exc:
        print(f"Hulk VdSwap probe: {exc}", file=sys.stderr)
        return 1

if __name__ == "__main__":
    raise SystemExit(main())
