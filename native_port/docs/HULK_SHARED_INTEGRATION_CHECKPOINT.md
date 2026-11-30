# NativePC shared integration checkpoint — 2026-11-30
Scope: AD010/Hulk-NativePC-Source/main, USA Xbox 360 game to independent Windows x64.
This file records evidence and gates, not a claim of completion. All chat workstreams must
re-read actual HEAD and inspect current diffs before writing. Do not restart extraction.
Original PC2008 D3D9/Win32 ASI work in pc2008_mod/ is a separate workstream.
Private original assets and existing offline banks remain in AD010/hulk-cloud;
do not publish game binaries, archives, saves, generated proprietary data or credentials.

## Confirmed GitHub baseline before this commit
- main: af06728524805bfd60e7b856e447c97b08a122d6
- Last successful manual Windows Release #200: 955875b1b60ef7bb6b24833fcc780a4ba50f4291
  https://github.com/AD010/Hulk-NativePC-Source/actions/runs/46307978907
- Six commits after that successful build, not yet proven by a new Windows Release.
- integration/xex-native-ui-20261129: 0 ahead / 159 behind main; already contained.
- ci/native-x-d140-migration: 69 ahead / 2168 behind main; do not merge wholesale.
- Recent main changes: c10c6432c328 (opt-in observed EoR pass ledger),
  ea1cd514c9a6 (Havok typed graph), af0672852480 (replacement XAudio2 room state).
- Local isolated test executables for these three changes ran successfully;
  full Windows build and game acceptance are separate requirements.

## Acceptance matrix
| System | Existing evidence / source path | Remaining release gate |
|---|---|---|
| EoR Vulkan | eor_xdk_hook_bridge.cpp, eor_native_frame_executor.cpp, eor_diligent_aot_backend.cpp | First complete authentic scene Draw/Resolve/Present, not fallback or synthetic frame. Inspect first rejected source Draw; never relax admission to mask missing glyphs/materials. |
| Original UI | eor_original_frontend_exit.h, eor_original_pc_menu.h, eor_pc_prompt_bank.h | Actual original frontend/pause pages Graphics/Controls/Exit, PC glyphs from HEORPCU1, cursor and Esc, visual proof. No ImGui substitute. |
| Input | launcher/native_input_win.cpp, native_mouse_rearm.h | Keyboard and native mouse, 175% DPI, Alt+Tab and focus recovery, no controller required. |
| Havok | eor_original_havok_catchup.h, eor_havok_packfile.cpp | Original 60 Hz scheduler already source-pinned; native object instantiation, class layouts, MOPP and solver not yet proved. Preserve original Xbox collision content (2600 records vs 825 PC). |
| Audio | eor_native_audio_xaudio2.cpp | Native playback of real original FMOD events, sample selection, looping, child events, spatial/DSP; remove compatibility route only after audible verification. |
| Saves | native_pc_progress_store.h, native_pc_save_migration.h | Documents/SEGA/The Incredible Hulk, native read/write/reload with all fields retained; no XUID/XAM, no silent loss or retail PC overwrite. |
| Assets | eor_archive.cpp, eor_original_archive_layout.h | Native Data/Assets layout, authenticated Xbox resource family, no mandatory XENON tree or default.xex at launch. PC assets only as proven technical references. |
| Shaders | eor_spirv_bank.cpp, eor_diligent_spirv_shaders.cpp | Source-authenticated bindings, actual full-frame material and PSO coverage, no substitutions. |
| Runtime | BUILD_WINDOWS.ps1 and existing single manual workflow | Standalone Windows x64 without Xbox runtime/ReXGlue/NativeX/Xenos imports; verify actual packaged binaries, not just configuration flags. |
| Display / performance | eor_win32_vulkan_host.cpp | Physical 2560x1600 and other PC modes, no fixed 720p or forced upscaling, HDR, correct projection, stable 60+ FPS with original physics, destruction/HUD/LOD correctness. |

## Working rules
One existing manual Release workflow only. No force push, no whole-branch reset,
no blind upstream SDK replacement. Use current HEAD and compare-and-swap writes.
Do not report a passed test unless actually executed, or mark a system complete
on static code evidence alone. Do not call a synthetic Vulkan scene a full game frame.
No archive re-extraction from scratch. Keep private data separate from source.
Before claiming release, record exact SHA, Actions run, full game visual/functional
proof and measured FPS. This is the shared checkpoint to update as evidence changes.
