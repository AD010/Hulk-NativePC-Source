# Hulk — NativePC and direct XEXRecomp development (source-only workspace)

This public repository contains project source code and build scripts, not game data.

**Contribution rule:** `main` is the only writable branch for every agent, chat and workstream. Do not create feature/experiment branches, worktrees, forks or routine pull requests. Read [BRANCH_POLICY.md](BRANCH_POLICY.md); the source-preflight and Windows build entrypoints enforce the main-only rule.

**The Incredible Hulk (2008)** is owned by its respective rights holders. No Xbox 360 `default.xex`, XEXP Title Update, ARC/IND files, game assets, decrypted PPC images, or generated guest-code output may be committed here.

The project's production rendering implementation is the **native EoR Vulkan renderer** in `native_port/`: the Windows game target builds and links its original EoR resource, shader/material, Diligent/Vulkan and frame-execution components. The direct XEXRecomp work under `xexrecomp_port/` is the migration of the guest/runtime side; it must retain EoR as the primary renderer rather than silently replace it with the upstream SDK renderer.

## Current Windows build state

There are two relevant source/build layers, not two equivalent finished game releases:

- `native_port/CMakeLists.txt` defines the existing `incredible_hulk` game target. On Windows, `HULK_EOR_ONLY` defaults on. The app forces `hulk_eor_vulkan_replay` and `hulk_eor_exclusive_vulkan`, calls `EorInitialize`, and the target links `hulk_eor_native_resources`, `hulk_eor_native_gpu` and the independent Win32 Vulkan host. In this mode the EoR Vulkan host is the sole presentation owner; NativeX's renderer is not the selected renderer. This production path still relies on the transitional ReXGlue guest/runtime integration.
- The single `.github/workflows/hulk-free-windows.yml` is manual-dispatch only and defaults to `native_port`. That job builds the established `incredible_hulk.exe` through `native_port/BUILD_WINDOWS.ps1 -EorNative` and links the EoR renderer, but still uses the transitional ReXGlue/XDK guest runtime and stages `rexruntime.dll` plus `rexgpu-xenos.dll`. It is not yet the independent retail runtime.
- The optional `xbox_nativepc` choice builds the direct XEXRecomp research candidate from `xexrecomp_port/`. It is not linked to the EoR GPU/Present path. A separate EoR Vulkan pixel-test stage verifies renderer libraries and fixtures, not XEX-to-EoR gameplay integration. The `pc2008_asi` choice remains the unrelated original-PC bridge.

The engineering target is one Windows game: direct XEXRecomp guest/runtime execution feeding the existing native EoR Vulkan renderer and its verified original Draw/material/texture/depth/Resolve/Present path. Do not remove or demote the EoR renderer to make the XEXRecomp candidate build appear complete. The separate `pc2008_asi` target is the unrelated original-PC bridge.

A successful compiler/package run is not proof of an authentic gameplay frame. EoR source capture, complete material ownership, live GPU submission, native Present, original menu/input, audio/save and gameplay acceptance remain separate gates.

## Repository layout

| Directory | Purpose |
| --- | --- |
| [native_port/](native_port/) | Production EoR Vulkan renderer, source-verified Draw/frame execution, native Win32 host, original assets/materials/shaders and transitional ReXGlue guest bridge |
| [xexrecomp_port/](xexrecomp_port/) | Direct XEXRecomp migration candidate: PPC/VMX128 codegen, USA XDK 6534 HLE and standalone Windows runtime; EoR renderer integration is not yet complete |
| [pc2008_mod/](pc2008_mod/) | Separate Win32 Direct3D 9 modification for the original PC release |
| [ci/](ci/) | Build-time transformations, source checks, tests and private-input tooling |
| [tools/](tools/) | Optional reverse-engineering and GPU inspection tools |

Read [CLAUDE.md](CLAUDE.md) for the engineering contract, the [EoR integration checkpoint](native_port/docs/HULK_SHARED_INTEGRATION_CHECKPOINT.md) for the renderer/runtime boundary and remaining acceptance evidence, and [Actions](https://github.com/AD010/Hulk-NativePC-Source/actions) for actual build results. The [direct XEXRecomp README](xexrecomp_port/README.md) describes the migration candidate, not a finished EoR-rendered release.

Do not apply an incompatible European TU1 to the pinned USA executable. Keep public source free of copyrighted game assets and credentials.

**Start here:** [SECURE_BUILD_SETUP_RU.md](SECURE_BUILD_SETUP_RU.md).
