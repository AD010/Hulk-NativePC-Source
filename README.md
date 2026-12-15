# The Incredible Hulk — NativePC

This repository contains source code and build scripts for a single Windows x64 NativePC port. Game data, original Xbox 360 executables, decrypted guest images, and private EoR banks are not committed here.

## Architecture contract

- `main` is the only development branch.
- `native_port/` is the sole game application, Windows executable, renderer owner, and production release path.
- The original Edge of Reality renderer and its Vulkan implementation remain the production graphics path.
- PPC recompilation, guest memory, XDK 6534 HLE, kernel/XAM compatibility, and ABI translation are internal NativePC subsystems. They must be integrated into the existing application lifecycle and target; they are not a second game, launcher, runtime package, or release.
- Recompiler code and upstream-derived compatibility work may be retained as migration source while being integrated. It must not be built or packaged as an independent game target.
- `pc2008_mod/` is a separate modification for the original Windows PC release. It is not part of the NativePC executable.

## Current state — important

The repository is **not yet a completed standalone NativePC release**.

The existing `native_port/incredible_hulk` application still contains transitional guest/runtime integration. The PPC recompilation and XDK/HLE migration work has not yet been fully integrated into that application's startup, thread/guest-memory model, EoR command capture, Vulkan submission, and Present lifecycle.

A successful compile, static link, shader test, pixel fixture, or candidate archive is not proof of a playable game. Release acceptance requires testing the extracted production package: startup, authentic gameplay rendering and Present, original resources/materials/depth/Resolve, keyboard and mouse, menu, audio, saves, physics, and absence of Xbox emulation/runtime dependencies.

## Build entrypoints

- `native_port/BUILD_WINDOWS.ps1` and `native_port/CMakeLists.txt` are the NativePC production build entrypoints.
- `.github/workflows/hulk-free-windows.yml` contains the single NativePC Windows build gate and the unrelated opt-in original-PC ASI job.
- There is no separate XEXRecomp game target or XEXRecomp release package in the production workflow.

## Source layout

| Path | Purpose |
| --- | --- |
| `native_port/` | The one NativePC game, EoR Vulkan renderer, Windows host, resources, and guest/runtime integration |
| `pc2008_mod/` | Separate original-PC Win32/D3D9 modification |
| `ci/` | Build validation, source checks, private-input staging, and release audits |
| `tools/` | Reverse-engineering and inspection utilities |

Do not apply an incompatible European Title Update to the pinned USA executable. Keep copyrighted game data and credentials out of the public repository.
