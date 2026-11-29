# NativePC reference decisions — 2026-11-25

This is a short, persistent implementation reference, not a new extraction,
an audit backlog, or evidence that any external fix already works in Hulk.
Use the existing source, private banks, and current main; implement the
remaining runtime paths rather than expanding observational infrastructure.

## External evidence and immediately applicable decisions

- [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp#asynchronous-shader-compilation):
  prepares actual graphics pipelines as part of asset streaming, with boot-time
  preparation for UI/post effects that are not associated with streamed assets.
  Hulk: use existing HEORMAT2/HEORSPV1 and original model/material relations to
  prepare exact host PSOs before publishing a resident model. Key by full
  shader pair, vertex declaration, fixed render state, target formats and
  samples; retain current source-verified assets while replacements stream.
  A module bank alone is not a PSO bank. Never skip a persistent-output pass
  just because its pipeline is pending.
- [Dante's Inferno native renderer design](https://github.com/florinp93/hells-gate-recomp/blob/main/docs/NATIVE_RENDERER_DESIGN.md):
  practical DiligentCore Vulkan example. Their documented issues include
  draw-time patched vertex shader variants, retained literal constants,
  Resolve identity with changing dimensions, and two-byte-offset 16-bit index
  streams incorrectly aligned down to four bytes. Hulk: compare these specific
  mechanisms against existing live shader, vertex/index and Resolve code;
  do not transplant Dante addresses or assume its formats match EoR. Native
  resource creation/ownership belongs to the engine and host API, not a PM4
  packet player. Their document explicitly leaves CP removal as a separate
  milestone; do not confuse native GPU rendering with a completed runtime.
- [ITC-Recomp](https://github.com/Spooky098529/ITC-Recomp/blob/main/docs/rexglue-removal.md):
  public migration notes describe replacing heap, collision, audio and graphics
  adapters by subsystem. The repository says main's document is behind its
  dedicated migration branch; latest branch document was not retrieved in
  this review. Hulk: finish live host ownership and remove obsolete imports
  subsystem by subsystem; no new wholesale SDK dependency.
- [ReGPU](https://github.com/zer0ducksgiven/ReGPU) and
  [Reddit release discussion](https://www.reddit.com/r/decomps/comments/1xsktha/regpuglue2gpu_native_dx12_frameworks_for_llm/):
  useful shader/format reference, not the target architecture. Its README
  explicitly describes ring packets, Vd imports and EDRAM emulation.
  Do not integrate as the final independent renderer. User-reported FPS
  is anecdotal, not a benchmark for Hulk.
- [XenosRecomp](https://github.com/hedge-dev/XenosRecomp):
  offline HLSL to DXC SPIR-V/DXIL is a valid build-time technique, distinct
  from runtime hardware emulation. Reuse the existing private shader bank;
  only regenerate affected outputs if an actual compiler fix requires it.
- [Xenia Edge commits](https://github.com/has207/xenia-edge/commits/edge/):
  reference behavior only, no emulator dependency in final target.
  5317a83 caches present pipelines by swapchain format; f9431eb protects
  nonrepeatable draws from async PSO skips; a671574 orders Resolve barriers
  before copy; 4fb8372 handles centroid interpolation at MSAA edges;
  9a37a36, a5627ba, c47487a, 0558d62 correct clipping/culling/position
  arithmetic. Check equivalent native EoR behavior before adapting logic.
  None is established as the root cause of a particular Hulk artifact.
- [Khronos synchronization discussion](https://community.khronos.org/t/artifacts-when-resolving-msaa-depth-buffer-and-reading-in-later-render-pass/109558):
  preserve resource usage/layout and producer-consumer ordering across
  color/depth/Resolve sampling; use Diligent transitions correctly, avoid
  global waits when a precise dependency suffices.
- [Fix Your Timestep](https://gafferongames.com/post/fix_your_timestep/):
  separate fixed simulation and presentation; keep fractional remainder
  and interpolate presentation, do not vary physics dt with FPS. Hulk
  already has a source-verified original 60 Hz scheduler and catch-up
  path; complete real runtime integration and verify destruction, collisions,
  animation and input timing at multiple rates, including stalls. Do not
  double-step the world's existing scheduler or confuse catch-up with a
  native Havok replacement.
- [ResHax](https://reshax.com/topic/183-ultimate-tutorial-for-reverse-engineering-a-game-model-wip/)
  and [texture-format reference](https://reshax.com/topic/18588-reverse-enigneering-textures-using-raw-texture-cooker/):
  consult only for specifically unresolved layout/format questions; the
  existing Hulk archives and extracted catalogs must not be re-extracted.

## 2026-11-26 — Xbox360XEXRecomp reviewed source changes

The TGP482 SDK is a separate D3D12 runtime, not a ReXGlue fork. Adapt
only proven semantics into the existing EoR/Vulkan implementation.
Status below distinguishes source integration from gameplay acceptance.

- [e14876f3382ec77d91380188df37338d5f5e10ea](https://github.com/TGP482/Xbox360XEXRecomp/commit/e14876f3382ec77d91380188df37338d5f5e10ea)
  (2026-11-26 00:10:26 UTC): half-open scaled Resolve rectangles use
  pixel-center rounding, and the shader adjusts source origin/span for
  destination rounding and unequal source/destination scale. Hulk's
  [1b6521b128048f741e80d58a81c565a2c35e7148](https://github.com/AD010/Hulk-NativePC-Source/commit/1b6521b128048f741e80d58a81c565a2c35e7148)
  already implements exact same-grid fractional copies in
  eor_original_resolve_region.h. Preserve that fast path. For a verified
  differing-phase or differing-scale original Resolve, implement a separate
  shader pass with destination pixel-center mapping and source-coordinate
  compensation; preserve untouched destination pixels, samples/format and
  transitions. Do not loosen CopyTexture's exact-grid precondition.
- [baf71ae433fde6a9f54f9e1598d5d09634be98b2](https://github.com/TGP482/Xbox360XEXRecomp/commit/baf71ae433fde6a9f54f9e1598d5d09634be98b2)
  (2026-11-25 22:15:40 UTC): whole-pixel-center mode uses half a HOST
  pixel of position shift, with remaining interpolation compensation
  in pixel shader inputs. This is not merely a viewport/scissor reset.
  Hulk must first verify original PA_SU_VTX_CNTL and the affected shader
  semantics; account for separate X/Y scales at 16:10. Do not apply a
  global half-pixel offset or double-correct already translated shaders.
- [639bfc4f420c304f0701b9f0c7b20b8e9e15bca4](https://github.com/TGP482/Xbox360XEXRecomp/commit/639bfc4f420c304f0701b9f0c7b20b8e9e15bca4)
  (2026-11-25 21:59:08 UTC): despite its upload-ring commit title, the
  retrieved diff shows border colors, capture-induced command rebinding
  and raw float Resolve readback, not an upload allocator change. Hulk
  [4c9d119828c65690384d1e4a41a6f04580d05129](https://github.com/AD010/Hulk-NativePC-Source/commit/4c9d119828c65690384d1e4a41a6f04580d05129)
  integrates standard Vulkan black/white border modes in material and
  Resolve samplers; YCbCr and cube border cases remain unsupported.
  Windows compilation and actual image acceptance are still required.
  Do not claim upload-ring integration on the basis of the title.
- [c8e8d35b80ce78b4dfdc5c4f335e778bb720697e](https://github.com/TGP482/Xbox360XEXRecomp/commit/c8e8d35b80ce78b4dfdc5c4f335e778bb720697e)
  (2026-11-25 23:46:12 UTC): adds an optional PCF compare hook after
  flagged normalized 2D fetches and getWeights, not a universal shadow
  fix. For Hulk, identify exact original shader pairs and validate
  fetch/compare dataflow and depth format before changing SPIR-V; do not
  substitute hardware PCF globally. Preserve comparison direction,
  weights, addressing, precision and dynamic control flow. No affected
  Hulk shader identity or GPU result has been verified in this review.

## Owner's durable acceptance criteria

Independent Windows x64 native EoR Vulkan renderer, real host 2560x1600
16:10 and HDR, no colored flashes or upscale pixelation, improved LOD
and distance, original interactive EoR PC options replacing ImGui,
native mouse/keyboard, independent stable 60+ FPS and Havok with
destruction/collisions, native host audio (PC-compatible FMOD using
legitimately available assets and libraries), and native PC-style saves
in Documents/SEGA/The Incredible Hulk. Preserve PC save field semantics
and structure, allow a larger versioned file if needed for complete
state; no Xbox containers, XUID, emulated profiles or emulator state.
Physical controller support is a later enhancement, not a prerequisite
to these priorities. Final application must not depend on Xenia, ReXGlue,
NativeX, virtual Xbox controller or emulated Xenos/EDRAM/PM4 runtime.
Preserve license notices, never publish proprietary game resources.

Work from current main, preserve all newer commits after older CI starts.
No reset, repeat extraction, speculative CI series or diagnostics in place
of implementation. Tests are necessary for correctness, not a substitute
for a playable independent frame, complete native menus and verified
final Release ZIP. Build on owner command under the one manual workflow.

## 2026-11-28 — FCIP V2 original-menu and native-port acceptance

Owner supplied a classification diagram: final target is Native Port, not
Hybrid Emulation Port or AoT Emulator. Static translation of CPU code and
offline shader translation are allowed implementation/build techniques;
runtime console hardware emulation is not the release architecture.
User-visible acceptance is equivalent to an official Windows remaster:
original fonts, full native in-game menu hierarchy, distinct main-menu
Exit, physical desktop resolution, native audio/input/saves, stable physics
and frame pacing. Do not accept a renamed console storage row, a compact
one-line substitute or an overlay as the final PC menu.

Reviewed [FCIP main at 0f141ad659227d93bd42a4d460067371e9b1434a](https://github.com/TGP482/FCIP-XEXRecomp/tree/0f141ad659227d93bd42a4d460067371e9b1434a)
and [V2 release](https://github.com/TGP482/FCIP-XEXRecomp/releases/tag/V2),
published 2026-11-27 19:35:52 UTC. Source inspection only; the release
binary was not installed or run. License MIT; retain applicable notices.

- [options_menu.cpp](https://github.com/TGP482/FCIP-XEXRecomp/blob/0f141ad659227d93bd42a4d460067371e9b1434a/src/game/options_menu.cpp):
  adds distinct entries from existing engine widgets after original page
  initialization, adjusts original layout, uses the native scrollable list
  for names/values and sections, handles original activation/back/key
  events, restores reused pages, reapplies labels after localization.
  Hulk already has a source-pinned OriginalWidgetApi::CreateMenuRow and
  Find/SetRowText, but current DispatchOriginalPcMenu uses existing_only
  mode and StorageOption plus reused labels. The current code is transitional,
  not acceptance. Implement authentic new EoR row instances, positions,
  focus traversal and per-page callbacks from existing USA source evidence;
  verify ownership, lifetime and localized captions. CryEngine addresses,
  widget offsets and layouts are NOT EoR ABI and must not be copied.
- [exit_menu.cpp](https://github.com/TGP482/FCIP-XEXRecomp/blob/0f141ad659227d93bd42a4d460067371e9b1434a/src/game/exit_menu.cpp):
  dedicated main-menu Exit row opens the game's own Yes/No message box;
  confirmed exit requests WM_CLOSE. Hulk must add an equivalent distinct
  frontend action via its own verified native message-box/VM ABI and existing
  GameWindowRequestClose; cancel must preserve focus and all game state.
  A text confirmation inside PC Settings is not final acceptance.
- [menu_mouse.cpp](https://github.com/TGP482/FCIP-XEXRecomp/blob/0f141ad659227d93bd42a4d460067371e9b1434a/src/common/menu_mouse.cpp):
  collects Win32 pointer input on the window thread; the owning menu thread
  performs original hit testing, focus, selection, list navigation and
  modal handling. Hulk should use the same ownership separation with
  authenticated EoR hit testing and DPI/aspect-aware physical coordinate
  mapping, without requiring a virtual controller. Do not copy FCIP pad
  codes as the final native input design.
- [0f141ad pipeline change](https://github.com/TGP482/FCIP-XEXRecomp/commit/0f141ad659227d93bd42a4d460067371e9b1434a):
  source diff remaps recorded MSAA counts to current host settings and
  deduplicates prebuilt PSOs under a mutex. Adapt the cache discipline to
  existing EoR material/PSO cache with exact source identities and actual
  native attachment sample counts. Never skip a required world/HUD/Resolve
  draw while a PSO is pending. No new shader extraction is necessary.

SDK repository canonical name is now TGP482/Xbox360XEXRecomp (without the
old hyphen). Latest reviewed main
[196833f2f6982d99086558049160d765a004882e](https://github.com/TGP482/Xbox360XEXRecomp/commit/196833f2f6982d99086558049160d765a004882e)
2026-11-27 20:13:36 UTC changes D3DDevice_QueryBufferSpace to report
recorded-command occupancy during recording, preventing titles from
discarding a still-populated command buffer. Relevant semantic lesson:
preserve recorded command ownership and original begin/end sequencing
when replacing APIs, rather than reporting every buffer empty.
The SDK still has a platform compatibility layer; do not adopt it wholesale
or classify native menu additions as proof of a fully independent runtime.
Hulk's final renderer remains the existing EoR/Vulkan implementation.

None of these references demonstrates a submitted Hulk frame, completed
EoR menu, native FMOD event routing or native Havok runtime. Those remain
implementation and acceptance requirements, not completed features.

## 2026-11-29 — native PSO, XMA and direct-entry review

- [TGP482 cdaafd7617371f9c905d71f16c4388b54f943468](https://github.com/TGP482/Xbox360XEXRecomp/commit/cdaafd7617371f9c905d71f16c4388b54f943468): the D3D12 backend keys only effective depth/stencil control and places non-RT textures in shared heaps. Adapted the cache-key principle to Hulk in [2fcc83f170c2d3b2c8c6282338fa738102e02d6e](https://github.com/AD010/Hulk-NativePC-Source/commit/2fcc83f170c2d3b2c8c6282338fa738102e02d6e): ignore inactive depth/stencil fields and dynamic stencil reference in native Vulkan variant keys, preserve immutable masks and two-sided operations, validate raw source state before cache use and retain per-Draw reference. Eight compile-time assertions and standalone C++20 checks over 65,536 depth values passed; full Windows build/GPU performance unverified. Do not copy D3D12 heap placement: inspect existing Diligent Vulkan allocator, resource alignment, memory type and fence retirement first.
- [TGP482 4632d0310555af8cffeb34b728210b404fd697a9](https://github.com/TGP482/Xbox360XEXRecomp/commit/4632d0310555af8cffeb34b728210b404fd697a9): separates XMA frames for WMA Pro decoding, retains decoder state during temporary starvation, wraps PCM writes at ring boundary. Useful for independently verified Hulk XMA streams; do not substitute this for FMOD event routing or flush on temporary starvation. Verify codec, packet boundaries, channel order, loop state and end-of-stream before adapting; not integrated in this pass.
- [ITC-Recomp 070e79a20ff3d50aa31867f6812e40527acc8d4d](https://github.com/Spooky098529/ITC-Recomp/commit/070e79a20ff3d50aa31867f6812e40527acc8d4d): directly routes lifted callers by original address to hand-ported functions, with ABI-preserving wrappers and guarded original fallback. Hulk: audit verified USA callsites and actual dispatch to already implemented native functions; preserve argument/return and ownership semantics. No ITC addresses or console runtime copied. Not yet integrated in this pass.

## 2026-11-29 — FXC, jump analysis and HUD sampling follow-up

- [FCIP 57b6602eeb0488b7d9edbe1096d8e2d81a93af72](https://github.com/TGP482/FCIP-XEXRecomp/commit/57b6602eeb0488b7d9edbe1096d8e2d81a93af72): DOT2ADD refactored to xdot2 using the existing zero-aware xmul; alpha-test local renamed from pass to shown. FXC-specific compilation compatibility, not evidence of incorrect existing Hulk SPIR-V DOT2ADD. Do not invalidate or regenerate the 5194 bank without a demonstrated semantic discrepancy.
- [XEXRecomp 2eb513ab27378c3c69c10bf78aefc9f1b185b4ed](https://github.com/TGP482/Xbox360XEXRecomp/commit/2eb513ab27378c3c69c10bf78aefc9f1b185b4ed): switch removal is HLSL shader dispatch for FXC, not a generic PPC switch-table optimization; separate diff implements guest exception dispatch. No blind transplant into Vulkan or USA game code.
- [XEXRecomp f95278b2d621b8274ee964efd834aa9ac098d52c](https://github.com/TGP482/Xbox360XEXRecomp/commit/f95278b2d621b8274ee964efd834aa9ac098d52c): preserves register provenance for PPC ori/oris with zero immediate in jump-table analysis. Correct move/no-op semantics; audit the actual pinned Hulk analyzer for a missing case and verify USA callsites before codegen changes. Not integrated in this pass.
- [NG2 eb045b0de7f230a2be73c216c549a33c211854ed](https://github.com/gamboozino/ng2recomp/commit/eb045b0de7f230a2be73c216c549a33c211854ed): rounds its own final 720p picture scale upward to a whole factor within render scale. Hulk has an independent original target graph and fractional scissor mapping; do not force the entire game through 720p/letterbox or change native 16:10. Adapted the related texel-uniformity principle to the actual original PC prompt replacement: [53182eff8d5970c23834c47f85e552055e501ae2](https://github.com/AD010/Hulk-NativePC-Source/commit/53182eff8d5970c23834c47f85e552055e501ae2) uses destination pixel centres for nearest sampling, retaining exact integer replication and aspect fit. [c41049b554a5a6ce648d3a90c3dab70764dc02ea](https://github.com/AD010/Hulk-NativePC-Source/commit/c41049b554a5a6ce648d3a90c3dab70764dc02ea) adds patterned 5->3 and 5->10 tests. Independent JS arithmetic checked endpoint/midpoint range and integer replication for 1,048,576 dimension pairs; C++ regression and GPU image not yet run.
- [NG2 56f23d44ab6af69dfe17b8f196e9289e17b7b6cf](https://github.com/gamboozino/ng2recomp/commit/56f23d44ab6af69dfe17b8f196e9289e17b7b6cf): keeps original action slots and remaps virtual controller inputs with prompt updates. Hulk already uses live canonical PC binding tokens for original texture slots; keep native keyboard/mouse goals, do not import virtual controller remapping or game-specific addresses. Future verification: compare prompt labels and actual action bindings after live rebind, including tutorial and menu pages.

## 2026-11-29 — private original PC prompt bank (implemented)

The actual owner-supplied PC index SHA-256 is
`3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a`;
PC textures archive SHA-256 is
`a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c`.
All 24 original ui_key_*/ui_mouse_* records were located by exact indexed
CRC32 and TXFL name; all are single-level DDS DXT5, not BGRA8 DDS.
Offline decoded with Pillow DDS to RGBA8, retaining source dimensions and
alpha. The 143756-byte HEORPCU1 bank SHA-256 is
`f5a12728f15536fd4c91bf0da8af38ef80c78c2c3fdf583ef2deb9cc71c1703e`.
Private storage only: AD010/hulk-cloud commit
`e757e92c5751917fdfec5d18417a454aabfc4c85`, private_ui/HEORPCU1.xz.b64.
The existing manual Release verifies the compressed and decoded SHA-256,
then appends eor_offline/HEORPCU1.bin only to the private final ZIP and
includes its fingerprint in the build manifest. No proprietary bytes in
public Git or public artifacts. Source commit
[733e41c](https://github.com/AD010/Hulk-NativePC-Source/commit/733e41cebf160fd245f9544581af3e5a02c4b371)
adds exact bank record validation and prioritizes its real art in the
existing EoR HUD material replacement. Ctrl and Shift now use the retail
left-control/left-shift art; 15 individual tokens have authenticated art.
Composite WASD/arrows, wheel and animated prompts are stored, not yet
bound to verified corresponding live actions. Keep generated keycaps only
for missing art. A local g++ C++20 -Wall -Wextra -Werror test using the
exact committed loader header (identical Git blob) read all 24 actual
images, verified dimensions and transparent/opaque pixels, and rejected
seven malformed variants. Full Windows link and actual HUD rendering
remain unverified. Do not repeat extraction; reuse the private bank.

## 2026-11-29 — FCIP Vulkan/HDR and input follow-up

Reviewed actual upstream diffs:
- [6fc9007](https://github.com/TGP482/Xbox360XEXRecomp/commit/6fc900743f0f14e36d010f26eaeb33136e5736f9):
  D3D11 dynamic uniform ring discard invalidates previously bound offset contents;
  always upload swizzles per draw. Hulk native Vulkan validates live fetch swizzles
  and uses DISCARD per consumed float/shared constant block, no equivalent cached
  D3D11 offset observed. Do not add unnecessary descriptor copies.
- [cb915a0](https://github.com/TGP482/FCIP-XEXRecomp/commit/cb915a04a66cb146b31f331f810e697e728f983e):
  precompiles SPIR-V shader variants from recorded lists, but explicitly leaves
  Vulkan PSO creation to first draw/driver cache. Hulk already has authentic AOT
  shader bank, resident material PSO prewarm and persistent driver cache; do not
  replace this with FCIP HLSL or regenerate private shader bytes.
- [1706dd0](https://github.com/TGP482/FCIP-XEXRecomp/commit/1706dd085254c5b5dbc91295d83b096a114d9793):
  HDR10 swapchain on HDR desktop even for SDR game output; sRGB EOTF for SDR,
  paper-white peak limit, PQ encoding. Useful reference for native HDR output;
  current Hulk VulkanColorTransfer only authorizes exact or linear 8-bit copy.
  A proper new color-space-aware pass needs actual source transfer semantics,
  monitor HDR state, swapchain negotiation, gamut/PQ conversion and HUD treatment.
  Do not mark HDR working by blitting UNORM into HDR10 or changing format flags.
- [1993844](https://github.com/TGP482/FCIP-XEXRecomp/commit/19938447eb14813ccc16782e035edc1888b32bd9)
  uses entity angles instead of animated head bone; [a6dce17](https://github.com/TGP482/FCIP-XEXRecomp/commit/a6dce178916c8da03308f6f4c7ccb96bdaeb2c45)
  clears local-player reference on destruction. Hulk direct camera reads its owner
  from the configured slot each call. Adapted owner revalidation immediately
  before angle write and strict nonoverlapping aligned field/layout validation,
  including synthetic regression cases; not a complete lifetime lock or verified
  USA destructor hook. No CryEngine addresses copied. [1dbbba7](https://github.com/TGP482/FCIP-XEXRecomp/commit/1dbbba750de104b208452de32ae17973111ec41d)
  removes recent-pad gating, and [c6610cd](https://github.com/TGP482/FCIP-XEXRecomp/commit/c6610cd5522bdd7f535155c73bff1359218a52c5)
  preserves weapon sway; no evidence to apply weapon or pad-specific changes to Hulk.
- [96b4016](https://github.com/TGP482/Xbox360XEXRecomp/commit/96b4016dfbe23325811e02b1b0759d132b0cc141)
  fixes MSVC narrowing for VkImageAspectFlags; no matching runtime view constructor
  in the inspected Hulk transfer implementation. [39547be](https://github.com/TGP482/FCIP-XEXRecomp/commit/39547be20fd73d0715f80cb5aa22edbd19635200)
  fixes a D3D12 stream-output declaration; not a matching Vulkan draw path.
- [601b40e](https://github.com/TGP482/FCIP-XEXRecomp/commit/601b40e5ee545214c648edd20ba568e93902f6aa)
  adds AO and shadow cascades, [e532b4b](https://github.com/TGP482/FCIP-XEXRecomp/commit/e532b4bbe4776a8bfdad669aa2944bb83e35b72e)
  adds fog/clouds/caustics, [6dc1279](https://github.com/TGP482/FCIP-XEXRecomp/commit/6dc12791ce6089e9189c7b33a57a8ae305f05526)
  adds motion vectors/TAA. These depend on FCIP-specific pass identification,
  shader bindings and frame-history contracts; do not graft into Hulk before
  genuine EoR frame acceptance and verified original effect mapping.

## Native output and HDR10 reference follow-up

[6b59e2b](https://github.com/AD010/Hulk-NativePC-Source/commit/6b59e2b374943d0edc79d3f16c18fdec5ab3e4b5)
tightens the actual shared Win32 Vulkan transfer: full single-mip/single-layer
view validation, rejection of distinct wrappers aliasing a VkImage, known
source/target states and verified transfer layouts, and acceptance of an
SRV of the already-completed physical backbuffer without self-copy.
Retains exact physical pixel contract. Pinned DiligentCore
074060cfd1db73064d7a18cf40df86af6531520c confirms transfer-destination
usage for render-target swapchains, and GetVkCommandBuffer/EnsureVkCmdBuffer
keeps the command buffer eligible for submission and flushes barriers.
The exact committed present-contract header, HDR reference header, and
test (matching Git blob hashes) compiled locally with g++ C++20
-O2 -Wall -Wextra -Werror -pedantic and passed, including 4097 PQ samples.
The GPU translation unit has not been Windows-compiled or exercised.

FCIP's 1706dd0 inspired the explicit sRGB EOTF, Rec.709 to BT.2020 and
ST.2084 paper-white reference in eor_hdr10_reference.h. This is a CPU
reference, not a live HDR render pass or inverse tone mapper. Pinned
SwapChainVkImpl chooses the first matching VkFormat's color space;
do not infer HDR10 from RGB10A2_UNORM or UNORM input. Remaining required
work: explicit surface format + color-space pair negotiation including
VK_EXT_swapchain_colorspace, monitor/desktop HDR state and recreation,
verified source transfer function, offline-compiled SPIR-V output pass,
HUD/peak luminance policy, actual Windows HDR display validation.
Diligent's runtime GLSL/HLSL compilers are disabled in independent build;
do not reintroduce them just for HDR. AO/cascades, fog/caustics and motion
vectors/TAA remain gated on authenticated original target graph and
complete live EoR frame, not FCIP-specific pass signatures.
