# Hulk NativePC — pure Win64 cutover in progress

This directory contains the recovered NativePC host subsystems, the Win32/Vulkan host, converted host-package readers and GPU upload code, native CPU/Havok components, and the separate historical XEX research material.

**The standalone game port is not complete.** There is currently no verified, playable, zero-Xbox 'incredible_hulk.exe'. A successful compile of the host libraries is not a game build and must never be presented as one.

## Current NativePC source and validation paths

The canonical game-data family is the authenticated original USA
`INDEX.IND`, `MODELS.ARC`, `TEXTURES.ARC` and `TEXSTREAMS.ARC`. HPK/DDS
packages remain optional offline caches; they are not a prerequisite for the
original archive-backed source path.

The original archive-backed resource runtime is part of the zero-guest
NativePC build graph. It authenticates the USA index/census, owns the model I/O
worker, uploads source-decoded mesh buffers and exposes archive texture
residency without guest runtime-image APIs. Its immutable Diligent mesh-buffer backend is compiled once as
`hulk_eor_native_mesh_upload_backend` and shared with the optional HPK cache
and legacy renderer library targets; the NativePC resource paths do not carry
duplicate backend implementations. Standalone cube textures require
the independently verified inline-USA cube proof; other image views require
their authenticated mip layout. The runtime retains the Vulkan immediate
context and uses context-level flush/wait before teardown. Its public API
validates every model request and retry against the indexed USA Models group,
exposes strong resident-model references with original surface/material
texture candidate records, and keeps the raw worker and uploader private.
The runtime can resolve the resident model's exact surface slots to unique, authenticated TEXTURES.ARC payloads; these candidates still are not shader/sampler bindings. The runtime still
does not invent model placement, material-pass ownership or Draw commands:
the separate production EoR renderer remains an intermediate path whose Draw
provenance consumes XDK-captured records.

The single manual Windows workflow exposes three independent targets:

- `native_host`: configures `HULK_NATIVE_EOR_VULKAN_ONLY=ON` with
  `HULK_NATIVE_EOR_PC_GPU_ONLY=ON`. This isolated zero-guest graph builds the
  Win32/Vulkan host, the optional HPK package-GPU cache path, and the canonical
  original IND/ARC runtime (pinned-USA model/texture/stream readers, async model
  I/O, native Vulkan mesh upload and archive texture residency), plus CPU/Havok
  regressions. It returns before the XDK Draw/Present graph. It may create a
  private host-validation ZIP, but no game EXE or playable game ZIP.
- `pc2008_asi`: builds the separate original Windows x86/D3D9 ASI candidate.
  It does not share the NativePC renderer or its assets.
- `native_recomp_candidate`: a separate, explicitly transitional Windows QA
  target. It authenticates the original USA XEX and private EoR banks, then
  builds a direct XEXRecomp/PPC guest with the existing EoR Vulkan host. Its
  output is not zero-Xbox, not gameplay-certified and not a NativePC release.

The workflow also compiles the offline HPK/DDS converter and its synthetic
format tests. That step does not re-extract or export the already verified
private game archives. The zero-guest `native_host` target does not download,
stage, embed or execute `default.xex`, and does not produce a playable game
candidate. Keep the guest QA target outside the NativePC retail release path.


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

The same single manual workflow also exposes 'native_recomp_candidate' for explicitly transitional XEXRecomp gameplay QA; it embeds/executes USA PPC and must never be packaged or described as the zero-Xbox NativePC product. The 'native_host' target is the only zero-guest Win64/Vulkan host-validation path and does not produce a game executable. 'pc2008_asi' remains the separate original Windows x86/D3D9 bridge. Do not mix the PC2008 deliverables or 'pc2008_mod/' sources into the x64 NativePC game.

## Acceptance rule

A Windows compile, static library, test executable or package-exporter success is not gameplay acceptance. The project is complete only when a standalone x64 game executable launches and sustains authentic gameplay while the runtime dependency audit proves that no Xbox CPU, GPU, kernel or archive runtime is present.
