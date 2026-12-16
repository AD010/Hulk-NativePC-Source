# Project GAMMA → Hulk NativePC transfer audit — 2026-12-16

## Scope and decision

Reviewed the public Project GAMMA repository at commit
[5edd769c3924c2231fd9dff050883a9fdc721340](https://github.com/GenryTheFox0/Project-Gamma/commit/5edd769c3924c2231fd9dff050883a9fdc721340),
including the full eight-commit history, Beta 2 release, the 87 KB
`patches/Gamma-ReXGlue-D3D12.patch`, launcher, installer, session logger,
performance notes, and the separate SDK release metadata.

**No GAMMA runtime code is copied into NativePC.** Its renderer patch is
coupled to ReXGlue's Xenos D3D12 path, resolution-scaled guest surfaces,
Xenos texture cache and guest-memory address identity. The independent
NativePC/EoR renderer uses original EoR shader modules lowered to SPIR-V,
native Vulkan render targets, and a physical-resolution scene. Copying the
GAMMA code would reintroduce the renderer and ownership model this project
is replacing.

This is a compatibility decision, not a claim that all visual problems in
NativePC are fixed.

## The GAMMA grid correction is not a general-purpose filter

GAMMA's `dxbc_translator.cpp` specialization is keyed to the exact guest
shader hash `0x5C116C0F3A34DE24`. Its comment identifies a coordinate
permutation in groups of four pixels, driven by constant `c255`. The
specialization changes the resolution-scaled UV phase (rounding it in one
mode, zeroing the permutation phase in the host-colour mode). This is part
of the ReXGlue DXBC translation path; it is not an independent image
post-process or a general Vulkan fix.

GAMMA's companion `gamma_scene_cache.inc` and `render_target_cache.cpp`
bypass selected Xenos Resolve copies only when a long list of Xenos-specific
conditions hold: guest EDRAM tile layout, guest shared-memory address,
format, pitch, offsets, sample count and observed texture-reader identity.
`gamma_fx_assets.h` identifies effects by hashes of data in the Xenos
texture cache. Those pieces cannot be moved into the native renderer
without recreating Xenos address/cache semantics.

The GAMMA final pass in `genry_hulk_1080.hlsl` is explicitly a reconstruction
of a 1280×720 guest image to a larger display surface. It includes
Catmull–Rom reconstruction, anti-ringing and repeated-pattern suppression.
NativePC's EoR frame geometry instead requires a full physical-resolution
scene and rejects a guest-sized image as a valid native composite. Applying
that final pass would hide a source-rendering defect behind a scaler and
violate the native-pixel contract.

**Required next step for any grid-specific renderer correction:** capture
the failing native frame and identify its actual original EoR VS/PS SHA-256,
render-target format/sample count, viewport/scissor, and verified texture
fetch slots. Only then may a source-hash-locked SPIR-V correction be written.
The GAMMA hash is not evidence of an equivalent USA EoR shader. No match
was found in the public NativePC code or metadata during this audit.

## NativePC functionality already covering the transferable ideas

| GAMMA concept | Existing NativePC counterpart | Transfer decision |
|---|---|---|
| Local edge-aware smoothing / reconstruction | `native_port/src/eor_native_spatial_aa.h` and `eor_vulkan_color_transfer.cpp::DrawSpatialAa` | Already implemented as a native-resolution, five-sample SPIR-V pass; it is not a 720p upscaler. It is wired through `EorWin32VulkanHost::PresentOriginalColor` but the current `incredible_hulk.toml` default is `hulk_eor_spatial_aa=false`. Do not enable globally without a real-frame comparison. |
| Exact piecewise gamma handling | `native_port/src/eor_spirv_cube_gamma.h`, `eor_original_resolved_gamma.h`, `eor_native_xenos_gamma_present.h` | Already implemented against the original source-format/fetch contract. The 10 Dec correction fixes threshold comparisons, negative segment offsets and truncation correction; it preserves alpha and limits processing to authenticated components. Keep the mathematical source contract, not a Xenos renderer/cache. |
| Gamma numerical regression | `native_port/tests/xenos_cube_gamma_curve_test.cpp`, `native_port/analysis/HULK_NATIVE_CUBE_GAMMA_FIX_2026-12-10.md` | Already present. Tests cover all byte input values and threshold boundaries; a hardware frame comparison is still required for visual confirmation. |
| PC prompts that follow the active device | `native_port/src/eor_native_ui_prompts.h`, `eor_pc_prompt_bank.h`, `native_port/src/launcher/native_input_win.cpp` | NativePC already resolves verified original PC artwork from authenticated sampler/material ownership and canonical configurable PC bindings. Do not import GAMMA's Xenos-memory prompt substitution. |
| Mouse/keyboard controls and prompt switching | `native_port/src/launcher/native_input_map.cpp`, `native_input_win.cpp`, `native_port/tests/native_input_map_test.cpp` | Native Win32 Raw Input, direct camera path, focus-loss handling, press latches, remappable bindings and tests already exist. GAMMA's nonlinear XInput right-stick curve is not copied: it targets its own XInput fallback and needs a separate live feel/dead-zone comparison before any adaptation. |
| Save backup / restore and settings preservation | `eor_game_settings.h` and the NativePC save codecs | NativePC has source-recovered settings offsets, range validation and preservation of unknown bytes. GAMMA's launcher backup pattern is not a reason to replace the native save serializer. |
| Session diagnostics and crash reports | `native_gpu_autodiag.cpp`, `crash_report.cpp`, frame-executor timing | The native host already aggregates GPU/render faults and frame timings. GAMMA's allowlisted/redacted report is a useful UX pattern, but it does not justify adding a second logger or runtime dependency. |
| GPU selection | Diligent Vulkan device creation in `eor_win32_vulkan_host.cpp` | GAMMA's DXGI/DXCore/D3D12 adapter code is API-specific. Do not transplant it. If multi-GPU selection becomes a demonstrated problem, implement it at Vulkan physical-device enumeration using Vulkan device IDs/LUID where available and verify the selected device in logs. |

## GAMMA 60 FPS claim — not adopted as a timing patch

Beta 2's `Performance.md` records approximately 59.88 FPS around one early
QTE and 57.80 FPS over the following 30 seconds on one RTX 5060 system,
with three 300–319 ms stalls. The test used a 1280×720 scene in a
1920×1080 window; the notes say the guest clock and physics step stayed at
1/30 second. This is evidence for separating presentation cadence from
simulation time, not evidence of stable 60 FPS across the game.

NativePC already has a recovered fixed-tick scheduler in
`eor_frame_scheduler.cpp` and a native frame executor with explicit fence
completion and timing ownership. Do not copy a 30 Hz guest clock or replace
the EoR fixed-step contract with GAMMA's presentation setting. Any 60 FPS
change must preserve the original EoR/Havok tick and be proven across
loading, menus, QTE, destruction and long-running gameplay.

## Renderer and runtime separation boundary

The independent `HULK_EOR_ONLY` Windows path uses the standalone DiligentCore
Vulkan host and does not link the legacy NativeX renderer. That removes the
old Xenos rasterization/presentation path from the independent EoR renderer.

It does **not** by itself complete the final native rewrite of every original
game/runtime service. The audited SDK command-processing boundary still
contains guest progress/synchronization services (including interrupt/event
dispatch and WAIT_REG_MEM semantics); these are not the legacy Xenos draw
backend. The current build configuration also retains the XEX-recomp/guest
integration path. Removing those contracts without native replacements and
source-level evidence would break game progress, not improve renderer
independence. The Xenos GPU plugin/legacy renderer, PM4/EDRAM emulation and
guest IRQ/service dependencies must be retired by replacing their remaining
owners, then audited at the PE/import and runtime-call level.

Reference: `native_port/analysis/EOR_RETIRED_RENDERER_DEPENDENCIES_20261205.md`.

## Windows build validation blocker observed during this audit

At the current main revision
`b3ce4296a14ec4bb7936ae663bbbfb78ad3cfd34`, Actions run
[700](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/49885686976)
fails before producing a NativePC ZIP. The authenticated old compiler-cache
restore lacks a GitHub SHA-256 digest and is skipped; the build then proceeds
to a clean configure. The actual fatal gate is
`ci/audit_hulk_cpu_baseline.py`: compile commands from the pinned
DiligentCore checkout still contain `-mavx2` for multiple dependency
translation units (including GLEW, Diligent primitives and platform
sources). The current audit rejects them. This is separate from GAMMA and
separate from the renderer's grid/colour behavior. No build was dispatched
as part of this transfer audit.

## Result

- No ReXGlue, Xenia, Xenos GPU plugin, PM4/EDRAM renderer code, guest
  memory cache, D3D12 backend or Gamma launcher code was added.
- The compatible visual/math/input/save/diagnostic concepts are either
  already represented by native NativePC implementations or require
  source evidence that is not currently available.
- The GAMMA four-pixel permutation remains a donor-specific lead, not a
  valid NativePC patch. The next renderer fix must be derived from the
  actual failing USA EoR shader and native Vulkan frame capture.
