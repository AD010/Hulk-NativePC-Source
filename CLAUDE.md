# Hulk NativePC / original PC mod — source-only engineering contract

This file defines project organization and acceptance criteria for coding
agents. It is not a claim that the native port is complete.

## Two independent workstreams — never mix them

1. `native_port/`: original **Xbox 360 USA** The Incredible Hulk (2008)
   recompiled into Windows x64. Target: independent, native Edge of Reality
   Windows runtime and original game renderer rewritten for Vulkan, with
   authentic shader programs, materials, textures and host render targets.
   **No Xenia, Xenos PM4 replay, ReXGlue or NativeX renderer is intended
   to remain in the FINAL game rendering path.** The pinned
   `ElGuslml/rexglue-sdk` + `NativeXRenderer` are *temporary compatibility
   and reverse-engineering infrastructure*, not the finished port.
2. `pc2008_mod/`: separate mod for the existing **original Windows 32-bit
   Direct3D 9 game**. Build x86, preserve its real D3D9/DXVK input and
   assets, keep reversible INI/install/rollback. Never treat Xbox XEX
   callsites or texture formats as original PC source evidence.

Work only inside the existing `AD010/Hulk-NativePC-Source` branch `main`. This is a mandatory single-branch rule for every agent, all parallel chats, both workstreams and future sessions; do not create or use feature, work, fix, experiment, chat-specific branches, worktrees, forks or pull requests. Read `BRANCH_POLICY.md` and run `python ci/require_main_branch.py` before code work/builds. Re-fetch `main` before every commit and use an expected-HEAD check; on a concurrent update, re-apply the patch to the new HEAD and never force-push. The owner may change this policy only by editing `BRANCH_POLICY.md` on `main`. The owner's actual USA XEX, game assets, title updates, saves and copyrighted outputs belong **only in private local/runner storage**. Never publish game
binaries, GPU captures containing game assets, generated guest PPC source,
private original SPIR-V/shader bytes, private logs, secrets or token values.
Preserve upstream licenses and notices.

## Mandatory single-branch operation

- `main` is the only writable branch for NativePC, PC2008 Bridge, decompilation, documentation, tests and CI.
- Never create/switch/push task branches, worktrees or forks, and do not open PRs for normal work. Experiments stay opt-in and explicitly separated under the existing `native_port/dev/` or `ci/` paths on `main`; disposable experiments stay outside the repository.
- All parallel chats share `main`: fetch current HEAD immediately before every write; the new commit must parent that exact HEAD and the ref update must use an expected-SHA lease. If the lease fails, inspect intervening commits and re-apply only the still-needed patch. Never force-push, reset or overwrite.
- The build and source-preflight entrypoints enforce this rule through `ci/require_main_branch.py`. Keep GitHub Actions jobs restricted to `refs/heads/main`.
- Existing non-main refs are historical read-only references. Do not revive them. Remove one only after proving no open PR, unique unmerged content or active parallel-session dependency.

## Actual source layout (no unnecessary new repositories)

- `native_port/src/eor_*`: developing independent original Edge of Reality
  assets, meshes, shader-bank, material/sampler and frame renderer.
- `native_port/src/launcher/`: Windows integration, input, swapchain bridge.
- `native_port/BUILD_WINDOWS.ps1`: one local Windows build entrypoint.
- `native_port/analysis/` and `native_port/docs/`: source-only verified
  research, not a runtime patch oracle.
- `pc2008_mod/`: wholly separate original PC mod and profiles.
- `ci/`: verified source transformations, their regressions and audits.
- `tools/ghidra/`: optional local reverse-engineering helpers (no assets).
- `.github/workflows/hulk-free-windows.yml`: the **only** GitHub Actions
  workflow, manual `workflow_dispatch` ONLY. No automatic push, PR,
  schedule, temporary marker, second workflow or speculative release.

The 47 pinned NativeX compatibility transformations and 43 associated
regressions share a canonical staged build plan:
`Invoke-HulkNativeXCheckedPatch` in `BUILD_WINDOWS.ps1` combines 42
independent test-then-patch pairs; six special stages are explicitly
separate because they do not share the same dependency boundaries.
`ci/native_x_d140_dispatch.py::reviewed_patch_plan` is the only Python
reader of the expanded source plan; use it from CI and preflight tests.
The three Xenia Edge ReXGlue fixes (index pool, packed mip, scalar shader)
are grouped in `ci/patch_sdk_hulk_xenia_edge.py` with one suite
`ci/test_patch_sdk_hulk_xenia_edge.py`, still applied at the correct
different dependency stages. Do not resurrect obsolete per-fix scripts.

## Mandatory quality gates BEFORE a Windows Release

1. Source-only security: no game bytes, private archives, compiled games,
   cache files, credentials, copied SDK/guest code or one-shot markers.
2. Source-only Python tests and one canonical patch-order check must pass,
   including backward-compatible ReXGlue/NativeX pinned-SHA checks and the
   standalone MSVC source-unit link dependency inventory. Avoid tests that
   merely accept their own hard-coded expected strings.
3. Real C++ modules compile and link with all dependent sources; use strict
   MSVC `/W4 /WX` where supported. Consult the current Actions run and exact
   revision for the latest verified compilation result. Stop and correct
   errors with focused source and integration tests before requesting a release.
4. Only when all independent tests pass and the owner approves a final
   evaluation build may the one manual Windows Release be dispatched.
   Return success only with its real build SHA, complete passed job,
   artifact SHA, and a verified private archive. Never invent ZIP links.
5. RenderDoc and actual gameplay on Windows must verify image correctness:
   texture mip clarity, missing HUD/menu text, no red/yellow flashes,
   scene Resolve/depth/alpha, 2560×1600 16:10 presentation, 175% DPI,
   native mouse/keyboard, Alt+Tab, city LOD/pop-in, physics at 60+ FPS,
   save format and menu/audio stability. C++ tests/CI alone never prove
   better pixels. **Do not call the project a remaster until these pass.**

Do not start a series of speculative GitHub Actions runs. A failed build
should generate a concrete fix and a source-only regression; no new Release
until the complete source gate is green. Never bypass failed tests by
relaxing the source-only audit or suppressing compiler warnings.

## Engine ABI and rendering evidence — do not invent facts

- The real USA `default.xex` and exact verified PPC callsites are distinct
  from PAL/EU title updates, PC `HULK.EXE`, synthetic test callsites or
  guest wrappers. Never merge their addressing.
- Original XDK draw wrapper `r3..r10` snapshots or PM4 dumps alone do NOT
  prove EoR mesh, technique, material, shader identity, texture SRV,
  World/ViewProj camera ABI or original engine draw owner.
- Source-traced `Models.IND/ARC`, `Textures.ARC/TexStreams.ARC`,
  `ShaderEffects` AOT banks and original live game-frame evidence must
  agree before independent Vulkan PSO/Draw and 16:10 camera can render.
  No made-up geometry or texture bytes and no PM4 compatibility fallback
  falsely advertised as a successful new engine renderer.
- Use ReXGlue, Xenia Edge, XBE Recomp, Sonic Unleashed Recompiled and
  Zelda64Recomp as **architectural references**; don't copy protected
  source or assume their GPU/physics structure matches Hulk.
- Original PC mod's `ProtectOriginalHUD` safety can disable resolution/FOV
  overrides. Test real D3D9/HUD presentation before claiming any INI
  profile works as intended. No fake DLL or game executable in public Git.

## Durable native-port implementation references

Read [the 2026-11-25 reference decisions and owner's acceptance criteria](native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md) when resuming in a new session. Apply them to the remaining live runtime paths; do not turn the document into a repeat research or diagnostic stage.

## Final Windows-native runtime — architectural clarification (2026-11-26)

This clarifies the existing acceptance criteria, not a new workstream,
restart, extraction pass, or change to the owner's Work execution order.
Keep the independent live EoR/Vulkan frame and sole physical Present as
the first priority, then the existing graphics, performance, menu,
input/physics/audio/save and remaining runtime migration priorities.
Retain verified, mutually exclusive transitional fallback until its
functional replacement is validated; it is not an acceptable final path.

- Extend independence beyond graphics to the complete Windows x64 game
  runtime: replace guest XDK/kernel/CRT services, guest memory/address
  handling, threading, timing, synchronization, file/profile I/O and
  platform ABI adapters with appropriate Win32, MSVC/UCRT/STL and native
  Windows libraries, preserving actual game semantics. Statically
  recompiled gameplay logic is acceptable without a console runtime;
  adapt verified boundaries incrementally, not by a wholesale rewrite.
- Reuse existing private extracted resources and AOT banks. Prefer
  offline conversion of platform-specific vertex/index layouts, texture
  tiling/packing, formats, mip chains and material bindings, and native
  SPIR-V shader/PSO preparation before drawing. When a specific automatic
  shader translation is demonstrably wrong, reconstruct that original
  effect from verified Xbox and PC 2008 evidence rather than substitute
  a simplified effect. Use original PC assets/code behavior as a
  technical reference, not a reason to downgrade Xbox visual quality.
  Vulkan remains the primary backend; no new graphics backend is a
  prerequisite for completing it. Offline analysis/conversion tools
  may use console-format knowledge without becoming runtime dependencies.
- Build #182 is a visual regression baseline: the owner reports that
  colored flashes are practically absent. Preserve that improvement;
  investigate only actual regressions and remaining defects, comparing
  equivalent scenes/settings with #182 and the existing RPCS3 reference.
  Do not attribute every performance or image defect to console heritage
  without evidence.
- Final acceptance must demonstrate native live execution, not just
  a successful build, renamed wrapper or isolated GPU test: inspect
  linked dependencies and exercised runtime paths for residual
  Xenia/ReXGlue/NativeX, PM4/Xenos/EDRAM execution and Xbox system
  emulation, with no hidden console fallback in final native mode.
  Verify the actual game loop and image/physics/performance regression
  gates already specified above. Do not remove working paths before
  validated replacements or change the existing manual Release policy.

## Communication

Record concrete changed source paths and tests actually run. Report
compile success separately from GPU acceptance. Never imply unattended
work when it is not actively scheduled. The owner wants a properly tested
visual ZIP, not frequent intermediate changes or speculative claims.

## Owner's linear execution rule — 2026-11-30

This is a standing instruction for every subsequent NativePC session, including after conversation limits or agent changes. Read the [linear completion gates and checkpoint](native_port/docs/HULK_RESEARCH_CROSS_PLATFORM_2026-11-30.md#linear-completion-gate--owner-direction-2026-11-30), then establish the current actual HEAD and latest Release result. The dated checkpoint is historical; use the actual current evidence, not the old status.

Work on the first unpassed gate until its measurable acceptance criteria pass. Current critical sequence: successful game startup, full original EoR frame, graphical correctness, original menu, native input, Windows display integration, performance, Havok, audio, saves, runtime independence, final verified archive/playthrough. Resolve a dependency of the active gate if necessary, but do not introduce unrelated features, speculative optimizations, repeated extraction or research, or churn already verified systems. For each change, identify the exact defect and its reproduction, preserve previous passing behaviors, apply the smallest complete compatible fix, verify the focused regression and actual integration, then advance. A build, a commit or a synthetic test is not evidence of a visible game result by itself. Do not claim a gate passed until observed. Use existing donor research and forks to solve the current defect, not to repeatedly rewrite architecture. Do not change the manual-only Release policy or launch competing builds. If current evidence is unavailable while an authorized build runs, do not invent a cause or edit unrelated code merely to produce a commit. Keep the user's established goals and constraints across sessions; do not require them to repeat these instructions.

## Owner clarification: retail packaging and runtime transition (2026-11-30)

Do not prematurely remove `rexruntime.dll` or `rexgpu-xenos.dll` from a
development or test ZIP. Modify their source implementations and the EXE
call boundaries in place, preserving the ABI until verified Win32/native
replacements are exercised. The owner's final goal remains independent
Windows x64 execution, not a mandatory one-file EXE or an arbitrary ban
on DLLs. Required native runtime libraries and runtime asset directories
are explicitly permitted. Review provenance, redistribution rights and
actual imports/dynamic loads; explicitly list every required addition in
the packaging inventory. Never include development SDKs, build scripts,
headers, probes or redundant compatibility implementations. Do not rename
DLLs or statically link old console code merely to claim independence.
Keep the current two transitional DLLs until replacements have passed
the applicable functional tests. The existing EoR runtime bank directory
is a valid required resource directory. The latest release inventory is
a current allowlist, not a prohibition on adding legitimate native
libraries or resource folders as the implementation evolves.

## Owner's mandatory reuse-first continuation rule — 2026-12-07

Applies to both workstreams, all agents, parallel chats and future sessions.
Before any new extraction, analysis, conversion, decompilation or tests,
consult prior chat evidence available to the agent, actual main HEAD,
private continuation manifests, existing Library/Drive/runner files and
local workspace. Reuse the newest compatible verified output by its exact
identity. A conversation limit is never a reason to reset progress.
Do not redo a completed operation merely to acquire a fresh report.
Restore already existing bytes, not regenerate them. Re-execution is
permitted only for a concrete defect, changed dependency/ABI, invalidated
evidence, or indispensable integration regression; record the reason and
limit the scope to the affected part. If the newest bytes cannot be found,
record the missing artifact and continue independent unfinished work;
do not silently adopt an older generation as the current baseline.
Persist newly produced research, scripts, reports, and private generated
banks with SHA-256, exact generation, source commit and private storage
locator before ending a session. Keep original assets and generated
resource bytes out of public source. Never inflate progress with restored,
repeated or historical work. Do not claim tests that were not executed.

## Owner's no-placeholder / recovered-logic law — 2026-12-15

This is a mandatory engineering and release rule for every agent, session,
workstream, code change and final NativePC artifact. It is an acceptance
condition, not a style preference.

- Implement real game behavior. No placeholder functions, no-op bodies,
  empty-success returns, dummy data, fake shaders/materials/textures,
  synthetic scene geometry, guessed addresses, disabled error paths or
  code added only to make a build/test pass. A missing behavior remains
  an explicit failing/unimplemented gate until its real implementation is
  reconstructed and integrated.
- Do not add or retain instruction-level `[[hook]]` patches, callsite
  rewrites, detours, trampolines, runtime byte patches or callback
  interception in the final game path. This is a hard prohibition, including
  when a patch body is non-empty. Do not call a workaround "real code" merely
  because it mutates registers or memory.
- Replace each existing callsite hook with the recovered original instruction
  sequence/function body, or with a complete direct implementation at the
  exact original function/API entry resolved through the normal guest import
  or function dispatch. Preserve the original calling convention, all
  register/stack effects, memory writes, ordering, error returns and
  synchronization. The replacement must be ordinary control flow at the
  original ABI boundary, not a hidden interceptor.
- A direct function/API implementation is allowed only when its exact USA
  identity, address, ABI, arguments, caller context, state ownership and
  data-flow are proven. It must execute the full required behavior, have
  focused regression coverage and be exercised in integration. It must
  never return success while omitting original work. An unverified or
  convenient override is prohibited.
- Every pre-existing `[[hook]]` entry and hook-specific source file is a
  transitional defect to inventory and eliminate from the final executable.
  It does not count as a completed port feature even when its helper tests
  pass. Keep it only while the equivalent full implementation is being
  reconstructed; do not certify the subsystem or retail runtime until it
  has been replaced and verified.
- A Windows/XDK boundary adapter is acceptable only when the original
  service boundary is proven and the adapter invokes a real native Windows
  implementation with equivalent semantics, lifetime, failure handling and
  synchronization. It is not permission to fake the service or leave a
  console dependency hidden behind a renamed interface. Transitional
  adapters must be tracked and removed from the final retail path once the
  native implementation is verified.
- Renderer code must execute the recovered EoR material, shader, texture,
  depth, blend, resolve and present behavior. Do not substitute a clear,
  test triangle, fallback shader, constant color, guessed resource or
  successful no-op for a missing original draw path. A focused GPU test
  proves only that test; it is not proof of a complete game frame.
- For every reconstructed function or subsystem, record the USA function
  identity/address, disassembly or decompiler evidence, callers and
  argument/register mapping, memory/state effects, host-side implementation,
  failure cases, regression tests and integration evidence. Separate
  confirmed facts from hypotheses. Do not promote a hypothesis to code
  without a reproducer or additional evidence.
- Do not delete or weaken failing tests, skip a failed test, suppress the
  diagnostic, or alter a test's expected result to force green. Fix the
  underlying defect and add a regression that fails on the old behavior.
- A successful compile, static test, packaged EXE or ZIP is not completion.
  Final acceptance still requires the real Windows runtime, authentic
  original resources, first complete EoR in-game frame, visual parity,
  menu/input/display integration, stable physics/Havok, audio, saves,
  performance validation and inspection of all runtime dependencies.
  No claim of "complete port" before those gates are actually demonstrated.
- Use the Morrowind/TES III Complete Edition plus BTB's Game Improvements
  work as a quality-process benchmark: detailed issue-by-issue correction,
  faithful mechanics/data, explicit regression handling and sustained
  polishing. It is not permission to copy another game's implementation
  or to claim equivalent scope without evidence.

If an existing source path violates this rule, inventory it and replace the
placeholder or workaround with the real recovered implementation before
calling that subsystem finished. Preserve verified working behavior while
doing so; never rewrite or remove it blindly.
