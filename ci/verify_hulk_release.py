#!/usr/bin/env python3
"""Check the Windows game ZIP contains exactly the EXE, one TOML, and runtime DLLs."""
import argparse
import shutil
import tempfile
import tomllib
import zipfile
from pathlib import Path

from audit_hulk_runtime_imports import audit_directory, retired_renderer_imports

from hulk_release_inventory import runtime_files, check_inventory

CORE = runtime_files()
# Native EoR has no compatibility renderer or old upscaler runtime.
OPTIONAL = set()
RETIRED_KEYS = {"render_target_path_vulkan", "resolution_scale",
                "draw_resolution_scale_x", "draw_resolution_scale_y",
                "video_mode_width", "video_mode_height", "present_letterbox",
                "present_effect", "anisotropic_override"}
RETIRED_PREFIXES = ("native_x_renderer", "bind_native_x_renderer_", "hulk_native_x_")
DEVELOPER_ONLY_KEYS = {"hulk_mouse_diagnostics", "hulk_guest_thread_probe",
                       "hulk_world_stream_trace", "hulk_frame_probe"}


def verify_native_config(raw: bytes):
    config = tomllib.loads(raw.decode("utf-8-sig"))
    bad = sorted(key for key in config
                 if key in RETIRED_KEYS or key.startswith(RETIRED_PREFIXES))
    if bad:
        raise ValueError(f"Retired renderer settings in ZIP: {bad}")
    developer = sorted(DEVELOPER_ONLY_KEYS.intersection(config))
    if developer:
        raise ValueError(f"Developer-only settings in ZIP: {developer}")
    for key in ("hulk_eor_exclusive_vulkan", "hulk_eor_vulkan_replay", "hulk_eor_xdk_capture", "hulk_native_mnk", "hulk_native_mnk_force", "hulk_native_pc_saves", "hulk_xaudio2_output", "fullscreen"):
        if config.get(key) is not True:
            raise ValueError(f"Required NativePC release setting disabled or missing: {key}")
    for key in ("mnk_mode", "audio_mute", "vsync", "fullscreen_exclusive"):
        if config.get(key) is not False:
            raise ValueError(f"Required disabled release setting enabled or missing: {key}")
    if config.get("hulk_original_havok_catchup") is not False:
        raise ValueError("Release must preserve the original 60 Hz Havok scheduler")
    if (type(config.get("hulk_original_fog_distance_multiplier")) is not int or
            config["hulk_original_fog_distance_multiplier"] != 1):
        raise ValueError("Release must preserve original USA fog distances")
    for key in ("hulk_bind_forward", "hulk_bind_backward", "hulk_bind_left", "hulk_bind_right", "hulk_bind_confirm", "hulk_bind_primary", "hulk_bind_lb", "hulk_bind_rb", "hulk_bind_lt", "hulk_bind_rt", "hulk_bind_start", "hulk_bind_select", "hulk_bind_rstick_click", "hulk_bind_walk", "hulk_bind_menu_up", "hulk_bind_menu_down", "hulk_bind_menu_left", "hulk_bind_menu_right", "hulk_bind_back", "hulk_bind_secondary", "hulk_bind_alt_back"):
        if not isinstance(config.get(key), str) or not config[key].strip():
            raise ValueError(f"Missing default PC input binding: {key}")
    if type(config.get("hulk_guest_swap_fps_cap")) is not int or config["hulk_guest_swap_fps_cap"] != 0:
        raise ValueError("Release must default to uncapped frame rate")
    if (config.get("window_width"), config.get("window_height")) != (0, 0):
        raise ValueError("Release must default to physical desktop resolution")
    if config.get("hulk_world_anisotropy") not in (-1, 1, 2, 4, 8, 16):
        raise ValueError("Native world sampler preference invalid")


# Detect implementation-specific strings, not old key names intentionally
# retained by the executable's config migration. These checks supplement
# the source/link guards; they are not a full disassembly audit.
RETAIL_FORBIDDEN_MARKERS = {
    "incredible_hulk.exe": (
        "Win32 RawInput: messages=", "hulk_native_x_verify_only",
    ),
    "rexruntime.dll": (
        "hulk_guest_thread_probe", "hulk_world_stream_trace", "hulk_frame_probe",
        "[HULK/CPU-XTHREAD]", "[HULK/CPU-AFFINITY]", "[HULK/STREAM]",
        "[HULK/FPS] VdSwap rate=",
    ),
    "rexgpu-xenos.dll": (
        "hulk_guest_thread_probe", "hulk_world_stream_trace", "hulk_frame_probe",
        "[HULK/FPS] VdSwap rate=",
    ),
}


def verify_retail_binary_markers(archive, name):
    markers = [(label, label.encode(encoding))
               for label in RETAIL_FORBIDDEN_MARKERS.get(name, ())
               for encoding in ("ascii", "utf-16-le")]
    if not markers:
        return
    overlap = max(len(value) for _, value in markers) - 1
    tail = b""
    with archive.open(name) as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            data = tail + block
            for label, value in markers:
                if value in data:
                    raise ValueError(f"Retired developer implementation in {name}: {label}")
            tail = data[-overlap:]


def verify(path: Path, *, embedded_guest_sync=False):
    with zipfile.ZipFile(path) as z:
        entries = z.infolist()
        names = [info.filename for info in entries]
        check_inventory(names, runtime_files(embedded_guest_sync), OPTIONAL)
        if any(info.is_dir() or "/" in info.filename or "\\" in info.filename for info in entries):
            raise ValueError("Unexpected subfolder in release ZIP")
        if any(info.file_size == 0 for info in entries):
            raise ValueError("Release contains empty files")
        if z.getinfo("incredible_hulk.toml").file_size > 2 * 1024 * 1024:
            raise ValueError("Release configuration exceeds size bound")
        verify_native_config(z.read("incredible_hulk.toml"))
        for name in names:
            verify_retail_binary_markers(z, name)
    return names


def report_runtime_imports_in_zip(path: Path, *, embedded_guest_sync=False) -> None:
    """Read imported DLL names only; never place source/game bytes in logs.

    The Windows Actions job has MSVC dumpbin on PATH. Known retired imports
    fail the package; other unresolved imports are deployment diagnostics.
    Runtime imports do not verify Vulkan render logic,
    and a missing DLL is NOT fixed by injecting a random wrapper.
    """
    if not shutil.which("dumpbin"):
        if embedded_guest_sync:
            raise ValueError("Embedded sync requires PE import verification")
        print("[HULK/PE-IMPORTS] dumpbin unavailable; import audit skipped")
        return
    with tempfile.TemporaryDirectory(prefix="hulk-pe-imports-") as tmp:
        root = Path(tmp)
        with zipfile.ZipFile(path) as archive:
            for name in archive.namelist():
                if Path(name).suffix.lower() in (".exe", ".dll"):
                    (root / name).write_bytes(archive.read(name))
        try:
            report = audit_directory(root)
        except (ValueError, RuntimeError, OSError) as exc:
            # Never break a previously valid package due solely to a
            # missing diagnostic tool; ZIP validation above remains strict.
            if embedded_guest_sync:
                raise
            print(f"[HULK/PE-IMPORTS] audit inconclusive: {exc}")
            return
    retired = retired_renderer_imports(report)
    if embedded_guest_sync:
        if any(dll.casefold().startswith("rexgpu-")
               for deps in report["binaries"].values() for dll in deps):
            raise ValueError("Embedded sync still imports an SDK GPU plugin")
        if report["unresolved_external"]:
            raise ValueError("Embedded sync has unbundled non-system PE dependencies: " +
                             ", ".join(report["unresolved_external"]))
    if retired:
        raise ValueError(f"Independent release still imports retired renderer modules: {retired}")
    print("[HULK/PE-IMPORTS] VC++ Redist dependencies:",
          ", ".join(report["requires_system_vc_redist"]) or "none")
    print("[HULK/PE-IMPORTS] Non-system DLLs not bundled:",
          ", ".join(report["unresolved_external"]) or "none")
    # No DLL is copied automatically. Investigate each import and its
    # redistribution license before modifying the portable release.


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--config-only", action="store_true",
                        help="Validate the actual Release TOML before compilation")
    parser.add_argument("--embedded-guest-sync", action="store_true")
    args = parser.parse_args()
    if args.config_only:
        if args.archive.stat().st_size > 2 * 1024 * 1024:
            raise ValueError("Release configuration exceeds size bound")
        verify_native_config(args.archive.read_bytes())
        print("Hulk Release TOML verified before compilation")
        return
    verified_names = verify(args.archive, embedded_guest_sync=args.embedded_guest_sync)
    print("Hulk release ZIP verified:", ", ".join(verified_names))
    report_runtime_imports_in_zip(args.archive, embedded_guest_sync=args.embedded_guest_sync)


if __name__ == "__main__":
    main()
