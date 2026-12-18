# The Incredible Hulk — Windows dual-runtime project

This repository contains source code, reverse-engineering tools and build scripts for two independent Windows entrypoints that are intended to live in one installation tree. Original game executables, original PC/Xbox archives, mapped images, private shader banks and other copyrighted game-derived bytes remain in owner-controlled private storage.

## Product architecture

The intended delivery has two separate processes and two explicit architecture targets:

- **Classic PC — Win32/x86, Direct3D 9:** the original HULK.EXE remains unchanged; pc2008_mod/ supplies the x86 ASI and input-proxy route. It retains the original PC resource format and x86 calling conventions.
- **Remastered — Win64/x64, Edge of Reality Vulkan:** native_port/ owns the native Windows host and EoR Vulkan renderer. It is a separate executable and does not load the x86 ASI.

The two code paths must remain separate at the executable, runtime, ABI, shader and physics boundaries. The integration point is the **development-time source/evidence catalog and the final installation package**, not a shared process or a forced common runtime. A single metadata-only asset catalog should link authenticated source identities to separate PC-D3D9 and NativePC-Vulkan cooked outputs. Share cooked bytes only where the representation and runtime semantics are proven identical.

The target is one installation directory with both entrypoints. No third launcher is required. See [the dual-runtime delivery and asset-pipeline contract](pc2008_mod/docs/DUAL_RUNTIME_DELIVERY_CONTRACT.md).

## Matching, decompilation and asset cooking

Continue from saved PC and Xbox extraction inventories, mapped-image checkpoints, archive manifests and matching ledgers. Do not repeat completed extraction or regenerate an existing bank because another target needs it. Runtime observations in development builds may enqueue unresolved function/shader/model/material/texture/physics/audio identities; matching, decompilation and shader translation then happen incrementally in the offline cook pipeline. Retail builds consume only outputs with target-specific evidence. There is no unreviewed in-process JIT decompilation or placeholder asset fallback.

A PC D3D9 shader candidate is not a Vulkan shader; a PPC/XDK object layout is not an x86 PC layout. Preserve per-target source ownership and promotion gates.

## Current state — not a finished dual-runtime release

- native_port/ has a successful Windows x64 candidate build/package at commit 0b488fa48b8d218928a66d6306fdded1a0d0f221 (Actions run #848). It has **not** demonstrated a complete authentic in-game EoR Vulkan frame, a ReX-free CPU/kernel runtime or a playable final release.
- pc2008_mod/ has an original-PC x86 ASI bridge and offline resource-preparation tooling. The model/effect/shader and destruction work is still partly candidate-only; the December 17 Emissive test archive has not been installed or gameplay-tested.
- PC2008, NativePC and shared decompilation remain separate source workstreams. Their counts and checkpoints must not be merged as if they were one completion percentage.

A successful compile, static link, archive rewrite, offline shader comparison or structural Havok replay is not proof of live gameplay or visual parity. Keep the states candidate, offline-validated, runtime-verified and gameplay-verified distinct.

## Build entrypoints

- native_port/BUILD_WINDOWS.ps1 and native_port/CMakeLists.txt are the x64 NativePC candidate build entrypoints.
- pc2008_mod/ contains the original-PC Win32/D3D9 ASI, installer, resource-preparation tools and target-specific tests.
- .github/workflows/hulk-free-windows.yml remains the only existing manual Release workflow. Do not add a second workflow or dispatch a private Release/package job without owner approval.

## Source layout

| Path | Purpose |
| --- | --- |
| native_port/ | x64 NativePC application, EoR Vulkan renderer, Windows host and guest/runtime migration |
| pc2008_mod/ | x86 original-PC D3D9 ASI bridge, matching and target-specific resource conversion |
| ci/ | source gates, conversion tests, package/import audits and private-input staging |
| tools/ | reverse-engineering and inspection utilities |

Do not apply an incompatible European Title Update to the pinned USA executable. Keep copyrighted game data, credentials and game-bearing captures out of the public repository.
