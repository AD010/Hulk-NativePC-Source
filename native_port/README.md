# Hulk NativePC — pure Win64 cutover in progress

This directory contains the recovered NativePC host subsystems, the Win32/Vulkan host, converted host-package readers and GPU upload code, native CPU/Havok components, and the separate historical XEX research material.

**The standalone game port is not complete.** There is currently no verified, playable, zero-Xbox 'incredible_hulk.exe'. A successful compile of the host libraries is not a game build and must never be presented as one.

## Active NativePC validation path

The active main-branch workflow now runs a host-only validation path:

- Workflow: '.github/workflows/hulk-free-windows.yml'.
- CMake mode: 'HULK_NATIVE_EOR_VULKAN_ONLY=ON' together with 'HULK_NATIVE_EOR_PC_GPU_ONLY=ON'.
- Native package GPU layer: 'hulk_eor_native_pc_gpu'.
- Native package composition root: 'NativePcGameRuntime' (`eor_native_pc_game_runtime.*`), which owns the authenticated AOT package, package-only model/texture catalog, Vulkan mesh upload backend, asynchronous world-model stream and GPU-safe teardown.
- Native Win32/Vulkan device and swapchain library: 'hulk_eor_win32_vulkan_host'.
- Native CPU/Havok regression targets: the 'eor_native_havok_*_test' targets.
- Converted package contract: 'models.hpk' and 'textures.hpk'.
- Complete USA AOT source package: 'hulk_shader_bank.bin', 'HEORMAT2.bin', 'HEORREF1.bin' and 'HEORSMP1.bin'. The runtime accepts these beside the HPK files or under 'eor_offline/'. 'HEORVRT1.bin' and 'HEORCND1.bin' are retained in the private offline pack for later source-identity/material-candidate integration.

The PC-GPU-only CMake graph returns before constructing the original EoR source-call graph. It does not add the XDK Draw/Present capture, Xenos source texture decoder, XEX guest bridge, ReXGlue application, or an executable target. It builds native libraries and CPU regression executables only.

The validation workflow does **not** download, stage, embed, recompile or package 'default.xex'. It does not produce a game ZIP or a release candidate. `NativePcGameRuntime` now composes the existing asset and GPU services, but it is not yet called by a standalone WinMain or connected to a recovered game simulation/scene loop.

## Architecture boundary

There are three materially different pieces of work; they must not be conflated:

1. **NativePC host foundation.** Native Win64 CPU services, the Win32/Vulkan host, normalized HPK package access/upload, save/options/input services and the source-recovered Havok pieces. This is the current isolated build/test boundary.
2. **Original EoR renderer research.** The separate 'HULK_NATIVE_EOR_VULKAN_ONLY' graph still contains the original XDK source Draw/Present capture and source-call chronology. That is useful reverse-engineering material, but it is not the required PC-native renderer and is excluded from the PC-GPU-only graph.
3. **Legacy XEX/PPC research.** 'recompiler/', generated PPC code, guest ABI/runtime adapters and their tests are retained as historical/research evidence only. They are not the active NativePC validation path and must not be linked into or packaged with the final game.

Original Xbox-derived data may still be used offline as source material for decoding and conversion. That does not authorize an Xbox executable, guest CPU, emulated ABI, kernel/XAM layer, Xenos command processor, EDRAM path or XDK frame submission in the delivered Windows game.

## Remaining work before a real NativePC release

The current isolated build is deliberately not called a port. The following production items remain open:

- Recover and integrate the actual game/engine CPU logic as Win64 code; do not execute PPC code or emulate the guest ABI.
- Build a PC-native scene/frame pipeline that consumes normalized model, texture, material, animation, world and UI resources. Do not route runtime rendering through XDK Draw/Present capture or Xenos command processing.
- Finish Havok world, solver, collision, job/TLS and destruction integration from the source-derived ABI evidence. The current heap, memory-context, scheduler and queue tests do not prove full gameplay physics.
- Connect world streaming, animations, gameplay state, UI/menu, keyboard/mouse and camera, audio, native save/load and options to the recovered game logic.
- Add a real WinMain application target that initializes the native services and Vulkan host, loads the PC packages and runs the title without any console runtime dependency.
- Run the exact Windows x64 executable with authentic converted assets; verify a first scene frame, input, physics, audio, save/reload, alt-tab/display behavior and sustained gameplay.
- Audit the produced PE imports, resources, package contents and loaded modules. Reject 'default.xex', embedded PPC images, XEXRecomp/ReX runtime, XDK/XAM/XboxKrnl, Xenos/PM4/EDRAM and Xbox archive dependencies.

No empty HLE stubs, synthetic gameplay placeholders or fake release ZIPs are acceptable. Each recovered function must be tied to the USA image identity, calling convention, data flow and an appropriate regression/integration test.

## Legacy files and research separation

'BUILD_WINDOWS.cmd', 'BUILD_WINDOWS.ps1', 'generated/rexglue.cmake', 'recompiler/', 'indirect_funcs.toml', 'missing_funcs.toml', 'incredible_hulk_manifest.toml' and 'native_hook_addresses.txt' are retained for historical analysis and migration research. They are not instructions for building the final NativePC game.

The original PC 2008 ASI bridge is a separate product path in '.github/workflows/hulk-free-windows.yml', which is now a manual-dispatch-only PC2008 workflow. Do not mix its x86/D3D9 deliverables or 'pc2008_mod/' sources into the x64 NativePC game.

## Acceptance rule

A Windows compile, static library, test executable or package-exporter success is not gameplay acceptance. The project is complete only when a standalone x64 game executable launches and sustains authentic gameplay while the runtime dependency audit proves that no Xbox CPU, GPU, kernel or archive runtime is present.
