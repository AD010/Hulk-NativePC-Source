## Current NativePC Dataset integration and Windows CI state — 2026-12-30

- Current public `main` source revision: `2150a5bddb857639e62fa5143a2aad9d1554308f`. Windows run `52720668314` on older source `9c064a6…` failed at the known pre-fix loader callsite after source preflight and Vulkan configuration passed; the exact diagnostic was the new state reference not binding to the old `DatasetPackfileLimits` argument. The latest source fixes that callsite, persists the cylinder coefficient in `NativeOriginalArcGameRuntime::State`, serializes it with Dataset-store teardown/in-flight loads, and removes the unsynchronized raw-pointer check. Regression now covers valid-cylinder-then-invalid-cylinder rollback. Windows run `52721310804` (#1497) for `2150a5bddb…` is active; source preflight is still running. No full host build/CTest pass is claimed yet.
- `LoadDatasetHavokImageFromDocument` now returns verified `hkpRigidBody` / `hkpCylinderShape` source sidecar plans alongside the native packfile image and original MOPP snapshot. The caller owns persistent cylinder-finish state; Dataset ingestion applies plans to a private state copy and publishes it only after the complete result has been constructed.
- Regression fixtures cover catalogued USA class signatures/extents, MOPP rigid-body plans, rigid-body selector 7, cylinder source member bit patterns, repeated coefficient state and invalid-signature rollback. Both Dataset-entry and sidecar tests are included in the native-host build/CTest filter. Their result for this revision is still pending.
- This is source-state ingestion and portable finish planning only. It does not construct a live `hkpWorld`, solver/collision bodies or gameplay destruction. Native EoR memory-manager owner integration, Win64 VM semantics and indirect allocation dispatch remain open. Standalone WinMain/game loop, source-owned scene-to-Draw production, authentic gameplay Vulkan Present, UI/input/audio/save integration, final PE dependency audit and playable acceptance also remain open.
- Source pushes select only the zero-Xbox `native_host` job. `native_recomp_candidate` is an explicit manual-only guest QA target; PC2008 remains isolated in `.github/workflows/hulk-pc2008-bridge.yml`. Historical workflow notes below describe older revisions and are superseded by this current section.

## Current verified USA instruction-edge reconciliation — 2026-12-30

- Source tip before the current reconciliation write: `f2372e6714a47680073fcea9985cf6216b591212`. Audit and tests live in `ci/audit_usa_segment_manager_targets.py` and `ci/test_audit_usa_segment_manager_targets.py`. The pre-correction synthetic suite passed **15/15**; two new regression cases now cover exact non-BL instruction words, but the revised full suite has not yet been run. The real SHA-pinned USA PE/PData audit decoded 31,053 embedded PData records and matched all 31,053 CSV rows. The mapped PE `.text` and independently extracted ELF32/BE PPC text (12,252,451 bytes) were byte-identical.
- Exact USA input hashes: mapped PE `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`; PData CSV `155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a`. Private inputs stay outside public Git.
- **Direct instructions for the disputed UP/buffer helper:** the authenticated function `0x8288DE90..0x8288DF30` contains exactly one direct BL, at `0x8288DE90`, word `0x48003F99`, target `0x82891E28`. The target is an interior instruction (`stwx r27,r11,r7`) in PData owner `0x82891C38..0x82891ED4`, not a function entry. The DE90 function has no direct BL callers in the mapped USA `.text`.
- The three sites formerly listed as calls are not branches: `0x8288DED4` = `addi r7,r30,0x14` (word `0x38FE0014`); `0x8288DEF0` = `addi r8,r11,0x200` (word `0x390B0200`); `0x8288DF1C` = `li r24,0x13` (word `0x3B000013`). The audit and Windows gate verify both the single BL and these three exact non-BL instructions.
- The distinct function `0x8288D950..0x8288DE80` has no direct BL callers in the mapped USA `.text`. Its actual outgoing calls include BLs at `0x8288D990` and `0x8288DE04` to `0x82891E28`, an interior instruction in `0x82891C38..0x82891ED4`, plus other helpers. This does not establish XDK DrawVerticesUP identity or a vertex-stride meaning for `r11`.
- Verified XDK capture-kind map remains: kind 0 `DrawVertices` at `0x8288DF30`; kind 1 `DrawIndexedVertices` at `0x8288E318`; kind 3 `EndVertices` at `0x8288D8F8`. The audit checks seven direct BL caller/owner pairs. Kind 2 `DrawVerticesUP` is still unmapped to a verified USA entry/caller. Keep UP fail-closed and the captured `source_r11` only as provenance. Runtime logs showing UP=0 refer only to sampled frames.
- **USA memory-manager address-map correction (2026-12-30):** withdraw the entire prior CP283–CP285 claim that 0x824D4900, 0x824D5798, 0x824D6168 and 0x824D4598 are respectively a proven manager constructor, user allocator, user free entry and decommit routine. Those conclusions came from incorrectly rebuilding the already-restored XEX image as though its sections still lived at PointerToRawData. The authenticated mapped.bin is already laid out at RVAs: section bytes are read at image[VirtualAddress:VirtualAddress+VirtualSize]; its .text raw pointer addresses zero-filled bytes. On the correctly restored image, 0x824D5798 is blr (0x4E800020), 0x824D57A0 is 0x48001F28 (a non-link branch to 0x824D76C8), 0x824D4598 is stw r9,8(r3), 0x824D6168 is inside PData owner 0x824D6140..0x824D61A0, and 0x824D4900 is inside PData owner 0x824D48D0..0x824D4934. Exact byte/PData checks are now in ci/audit_usa_segment_manager_targets.py; the audit assigns no allocator semantic role or ABI to these addresses. Consequently, all old register-flow, direct-caller, 64-slot manager-table and CP283–CP325 owner-lifecycle claims derived from the incorrect image must be treated as unverified until re-derived from the mapped bytes and the original harness entry PC/register snapshot. The EoR allocator remains **not ported**; do not implement or wire a Win64 allocator from the withdrawn map.
- EoR segment manager remains **not ported**. Do not translate the CP283–CP325 entry ABI into Win64 until the original harness bytes and its PC/register setup are recovered completely and reconciled. Keep this separate from `NativeHeap`, `NativeHavokBackend` and the fixed-size pool.
- CPU Havok worker selector remains a separate, source-proven 0/1 selector stored at prepared-context `+0x08`, distinct from JobPop kind 0–14. Native builder rejects values >=2 and tests cover both valid values, invalid 2 without mutation, and dispatcher propagation. Windows QA script includes this test, but no hosted compile/test has yet exercised the latest changes.
- The separate USA CPU worker loop is now source-pinned by `ci/audit_usa_havok_worker_dispatch.py` and its six synthetic tests. The mapped-image audit locally passed the 672-byte worker extent/hash, 15 dispatch slots, 14 direct task BL targets/full body hashes, subtype-2 no-executor path and the 928-byte queue-completion helper. The manual Windows workflow now runs the test and real-image audit. No hosted run has exercised this new gate yet; this is evidence verification, not a native worker implementation.
- The manual Windows workflow still contains only transitional `native_recomp_candidate` (XEXRecomp/PPC/XDK QA), not a zero-Xbox host build. It now checks the one UP helper BL edge and three non-BL instruction guards on the restored private USA image; no hosted run has executed the new step yet.
- Product blockers remain: standalone `incredible_hulk.exe`/WinMain/game loop, independent native scene-to-Draw producer, authentic gameplay Vulkan Present, complete native CPU/Havok world/solver, UI/input/audio/save integration, final zero-Xbox PE dependency audit and gameplay acceptance.

## Current verified USA XDK entry and Havok selector state — 2026-12-30

- Source tip before this reconciliation: `f2372e6714a47680073fcea9985cf6216b591212`. The PData/XDK and Havok worker-dispatch audit tools are committed under `ci/`; their synthetic suites are part of the manual Windows gate. The PData tests had **10/10** locally recorded in their earlier checkpoint; the revised non-BL regression tests and new worker-dispatch tests have not yet been run as a complete local/hosted suite.
- Against owner-local mapped USA PE `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29` and CSV `155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a`, the audit decoded 31,053 embedded PData intervals, matched every interval to CSV, and verified 7 of 7 direct BL target/caller-owner pairs. No proprietary input was copied to the public repository.
- The source enum is `Kind { DrawVertices=0, DrawIndexedVertices=1, DrawVerticesUP=2, EndVertices=3 }`. The verified source entries are:
  - `0x8288DF30`: `DrawVertices` (kind 0), owner `0x8288DF30..0x8288E318), caller BL at `0x8267642C`, LR `0x82676430`, caller owner `0x82676400..0x82676444`.
  - `0x8288E318`: `DrawIndexedVertices` (kind 1), owner `0x8288E318..0x8288E770), five direct BL callers verified, including EoR paths `0x82640578) and `0x8265B420).
  - `0x8288D8F8`: `EndVertices` (kind 3), leaf instructions are `lwz r11,0x3484(r3); stw r11,0x30(r3); blr`. It is reached by direct BL at `0x82676340), LR `0x82676344), caller owner `0x82676328..0x82676368).
  - Kind 2 `DrawVerticesUP` is currently **unmapped** to a verified USA XDK entry/caller by this audit. This is not evidence that the game never invokes it; available runtime logs show `UP=0` in sampled frames, but that only describes those captures.
- `0x8288DE90..0x8288DF30` is a PData function, not a proven public `DrawVerticesUP` entry. The authenticated mapped-USA bytes decode its only direct BL as `0x8288DE90 -> 0x82891E28`; the function has no direct BL callers. The previously listed sites `0x8288DED4`, `0x8288DEF0` and `0x8288DF1C` are not calls: they decode respectively as `addi r7,r30,0x14`, `addi r8,r11,0x200` and `li r24,0x13`. `0x8288D950..0x8288DE80` is a distinct PData function with no direct BL callers; its direct calls include `0x8288D990` and `0x8288DE04` to `0x82891E28`, plus other helpers. The exact `lwz r11,0x3484(r3); stw r11,0x30(r3); blr` body belongs to EndVertices leaf `0x8288D8F8`, not DE90. Indirect routing, producer ownership and UP ABI remain unresolved. Keep UP fail-closed and `source_r11` as provenance only.
- The manual Windows audit now reports XDK kind coverage explicitly: verified direct-BL kinds `[0,1,3]`, unresolved kind `[2]`. It is a metadata/source-boundary audit; it does not create Vulkan geometry or a gameplay frame.
- Native Havok CPU worker selector is separately verified by USA code: caller `0x82530C78..0x82530D24` normalizes an input word to 0/1, worker loop `0x82530990..0x82530C30` forwards it to `0x8253DD20..0x8253DE4C`, which stores it at worker context `+0x08). It is not the JobPop subtype 0..14.
- The native worker context builder rejects selector values >=2 before resolving/writing mapped spans; dispatcher enforces the queue’s 2-worker limit. Tests cover worker selectors 0 and 1, full destination snapshots, invalid selector 2 without mutation, and selector 0 through the dispatcher. `ci/build_hulk_nativepc_direct.ps1` includes this test in its Windows QA build and CTest filter, but no hosted run has yet compiled/executed these newest edits.
- Current CI limitation: `.github/workflows/hulk-free-windows.yml` remains manual and contains the transitional `native_recomp_candidate` only. It builds a PPC/XEXRecomp/XDK QA candidate, not the intended standalone zero-Xbox product. The PData audit runs in this path after restoring the USA image; no hosted result exists yet for the current revision. The PC2008 bridge remains in its separate workflow.
- The latest full Linux source-only core success is run #98 / [52616276511](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52616276511) on SHA `9349f63306a9881b9710a31f6461b2b592e3b38c` (GCC 72/72, Clang 72/72, Python contracts pass, ASan/UBSan 4/4). It predates these PData/XDK and worker-selector changes and cannot certify the current HEAD.
- Recent CPU-baseline commits replace `-march=x86-64-v2` with `-march=x86-64` in the transitional build and patch verifier and retain `-mno-avx -mno-avx2`. This makes the configured x64 baseline SSE2-class; actual current Windows build and runtime validation are still outstanding.
- EoR segment allocator remains not ported; old CP283–CP325 function-entry/ABI labels are disputed by the USA PData/instruction audit. Do not derive native Win64 allocator code from those labels until the harness source/register setup and actual owner callers are reconciled.
- The product blockers remain: standalone WinMain/game loop, complete native game CPU/world logic, source-owned scene-to-Draw producer, authentic Vulkan gameplay Present, complete Havok workers/world/solver/collision/destruction, integrated UI/input/audio/save, final zero-Xbox PE dependency audit and gameplay acceptance.

## Current USA ABI and native worker selector reconciliation — 2026-12-30

- Current source tip for this checkpoint: `bd15d2db0c243d90529790d576d14d9b64ee9cd1`. Native worker-context edits in commits `04793951`, `f59ee91a`, `c4da848c`, `0ded3d17`, `a2d11dd1`, `f3ffccc2`, `669a60a1`, `0be31b00`, `b7ae46b9`, `cc06d9cc`, `9b7e4517` expose and validate the real CPU worker selector instead of misnaming it as a job-context address. The enum addition was appended to preserve existing diagnostic ordinals.
- Original USA caller chain is exact in mapped instructions: PData function `0x82530C78..0x82530D24` reads the first word at its incoming `r4`, sets `r4=1` only when that word equals 1, otherwise sets `r4=0`, then calls `0x82530990` at `0x82530CD8`. Worker loop `0x82530990..0x82530C30` preserves this normalized value in `r28` and passes it as `r6` to `0x8253DD20` at `0x82530A18`. The source helper `0x8253DD20..0x8253DE4C` stores the value unchanged at prepared-context offset `+0x08`. Therefore this is a distinct CPU-worker selector constrained to 0 or 1; it is not the JobPop task subtype selector (0–14) read from the job record.
- Native `NativeHavokWorkerTaskContextBuilder::Build` now rejects values 2 or above before it resolves or mutates guest-mapped spans. `NativeHavokCpuTaskDispatcher::PrepareAndProcess` also validates against `NativeHavokJobQueue::kWorkerSelectorCount == 2`. Regression source now covers selector 0 and 1 full-context hashes, direct builder rejection of selector 2, and dispatcher forwarding of selector 0. Three old undeclared `J` arguments in the test were replaced with the explicit `kWorkerSelector`.
- Windows validation script `ci/build_hulk_nativepc_direct.ps1` now builds `eor_native_havok_worker_context_test` and includes it in the focused CTest filter. The script is executed by the current manual XEXRecomp QA job; no such run has executed these newest commits yet. The source edits are committed but the new C++ regression is **not yet reported as compiled/passed** in this checkpoint.
- USA PData audit remains current: embedded `.pdata` yields 31,053 function extents; all 31,053 match the recovered owner-local PData CSV. Synthetic parser/caller-graph tests passed 7/7 locally. The manual workflow restores the private USA mapped image, runs the audit and checks `0x8288DE90..0x8288DF30`; no hosted run has yet exercised that step.
- UP/buffer preparation findings: the SHA-pinned mapped-USA disassembly shows one direct BL in `0x8288DE90..0x8288DF30`, at its entry (`0x8288DE90 -> 0x82891E28`), with no direct BL callers. The DED4/DEF0/DF1C words are ordinary `addi`/`li` instructions. The separate function `0x8288D950..0x8288DE80` has no direct BL callers; its internal BL edges are retained in the audit. The sibling `0x8288D458..0x8288D8F8` and wrapper `0x8288D908..0x8288D950` are separate PData functions and must not be collapsed into DE90 without an indirect-control-flow proof.
- `0x82737FD0` has no PData record but has many direct callers across the image; it is a shared low-level copy helper candidate, not a public draw API name. `0x8288DE90` has no direct BL callers. The sole static 32-bit image occurrence of its VA is the function-start entry in the embedded `.pdata` table at image RVA `0xF1988` (not a vtable or draw callsite). The candidate generic dispatcher `0x826763C8..0x82676400` loads a function pointer from an object-relative `+0x1D4) slot and uses `bctrl`, but it has no direct BL callers and no proven runtime link to `0x8288DE90`.
- No claim is made that `0x8288DE90` is the public XDK `DrawIndexedVerticesUP` entry or that `r11` is stride. The function's internal argument/copy behaviour is source-grounded, but its upstream owner and indirect dispatch table are unresolved. UP geometry remains fail-closed in the timeline validator; `source_r11` is provenance only.
- Workflow boundary remains unchanged: `.github/workflows/hulk-free-windows.yml` has only the manual `native_recomp_candidate` job, which builds a transitional XEXRecomp/PPC/XDK QA artifact. PC2008 runs in its separate workflow. Neither is a zero-Xbox game build, and no standalone `incredible_hulk.exe` or playable game is certified.
- The EoR segment allocator remains **not ported**. CP283–CP325 labels/entry ABI remain disputed by the authenticated PData and instruction audit. The original replay outputs may be retained as bounded execution observations, but not used as a verified native allocator contract until the exact harness PC/register setup and actual callers are reconciled.

## USA allocator replay evidence correction — 2026-12-30

- A new read-only audit tool is committed at `ci/audit_usa_segment_manager_targets.py`; its synthetic regression is `ci/test_audit_usa_segment_manager_targets.py` (5/5 passed locally) and is invoked by the existing manual Windows research workflow. The tool pins the owner-local mapped USA image SHA-256 `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29` and PData CSV SHA-256 `155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a`; the real local audit parsed 31,053 PData function extents. Only addresses, instruction words and direct-callsite metadata are emitted. No private image/PData is committed.
- The embedded PData table has 31,053 ranges and matches the owner-local CSV, but its ranges are not a complete non-overlapping list of callable PPC entrypoints. In the corrected loaded .text, several candidate sub-entrypoints start inside/without an exact PData boundary: 0x824D2EC8, 0x824D30B0, 0x824D31D0, 0x824D34B8, 0x824D38C0, 0x824D41F0, 0x824D4358, 0x824D4598, 0x824D4900, 0x824D5798, and 0x824D6168. Their roles must be established from instruction prologues, direct callers, incoming register flow and bounded execution, not inferred from the containing PData interval.
- The previous instruction interpretation of 0x824D5798/0x824D4598 was made from the wrong raw-to-loaded section mapping and is withdrawn. Exact current entry sequences are 0x824D5798: 7D8802A6 4826DA29 3BE1FEB0 9421FEB0 7C7D1B78 7C952378 7CB62B78 and 0x824D4598: 7D8802A6 4826EC29 9421FF30 7C7D1B78 7C9F2378 7CB82B78. The corrected instruction/caller map is machine-checked by the new EoR heap audit.
- The corrected loaded .text strongly corroborates the CP284 function-role labels for constructor 0x824D4900, user-block allocation candidate 0x824D5798, user-block free candidate 0x824D6168, and decommit candidate 0x824D4598: each has the described entry instruction sequence, and the constructor/free/decommit candidates have the exact direct callers listed above. The allocation entry has no direct BL caller, so its indirect owner/dispatch remains unproven. CP283–CP285 scenario counts remain bounded Unicorn runs with modeled kernel boundaries; they are not Windows VirtualAlloc/VirtualFree parity, multithreaded acceptance, or native Win64 integration. Do not discard those replay results, but require each harness input PC/register setup and each tested branch's source byte mapping to agree with this entry map before treating an individual fixture as an ABI conformance test.
- Direct-BL evidence is now recorded per allocator candidate: constructor 0x824D4900 from 0x824D2A5C/0x824D701C; free 0x824D6168 from 0x824D6EB8/0x82748530/0x8276A1A4/0x828B8E80; and decommit 0x824D4598 from 0x824D62D8/0x824D658C. The allocation candidate 0x824D5798 has no direct BL callers in the current text scan. Indirect bctrl, vtable, callback and object-owner routing remain unresolved; do not infer them from a zero direct-call count.
- **Allocator status remains: not ported.** Do not start a Win64 EoR segment manager based on the disputed CP283–CP325 labels. Keep it distinct from `NativeHeap`, `NativeHavokBackend` and `eor_allocator_pool_core.h`. The native provider, object/range invariants, locks, Windows VM semantics and a verified native owner replacement remain open.
- Current workflow note: `.github/workflows/hulk-free-windows.yml` now has only a manual `native_recomp_candidate` job, explicitly transitional XEXRecomp/PPC/XDK QA. There is no current `native_host` zero-Xbox job in that workflow. Do not describe this QA job as the native port or a zero-Xbox build. PC2008 remains in its separate workflow.

## Current source/asset reconciliation — 2026-12-29

- New native C++ sidecar plans are committed in `native_port/src/eor_havok_native_object_sidecars.{h,cpp}`: `hkpRigidBody` is admitted only with USA class signature `0x3224DE76` and serialized extent `0x200`; `hkpCylinderShape` only with signature `0x3E463C3A` and extent `0x60`. The rigid-body plan retains the source selector byte at +0xD8 as a numeric enum, not a guest motion/vtable pointer. The cylinder plan preserves the six source member payloads as IEEE-754 bit patterns and uses a separate persistent state for the source finish-global coefficient. No solver-visible native Havok instance is constructed.
- The new `eor_havok_native_object_sidecars_test` is part of the native core CMake graph and focused manual Windows source gate. Run [#98 / 52616276511](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52616276511) on code/test revision `9349f63306a9881b9710a31f6461b2b592e3b38c` passed GCC and Clang **72/72 CTests**, all Python source-contract suites, and GCC ASan/UBSan **4/4** selected regressions. The sidecar CTest itself passed under both compilers.
- The current `main` subsequently advanced to `ebe5b8cddfc61f500a350a935e2913611c4ac7c3`, which separates the manual NativePC and PC2008 workflows and updates the workflow-contract test plus one PC2008 README line. It did not change the sidecar C++ implementation. The new HEAD does not yet have a fresh Actions run; do not attribute run #98 to that newer SHA.
- The EoR segment allocator is **researched, not ported to Win64**. Private CP325 evidence executes the original USA PPC allocation/decommit paths in a bounded interpreter, including `0x824D4358`, `0x824D34B8`, and `0x824D4598`. The decommit ABI consumes 16-byte units, not bytes. Reserve/commit/decommit NT calls were modeled at the import boundary. This does not supply a native NT virtual-memory provider, manager constructor/64-slot ownership, indirect callback route, full caller graph, concurrency/locking, or live NativePC owner integration. Keep this separate from the existing `NativeHeap`/`NativeHavokBackend`; do not substitute one for the other.
- The USA mapped image and PData are accessible again from Library checkpoint `Hulk_Decomp_Checkpoint_2026-12-05_04.zip` and have been SHA-verified against the existing CP352/CP353/CP325 records. No XEX was re-extracted. Checkpoint #241 was also restored and its 942 entries verified. The exact Kimi-named ZIP and the original GAMMA source ZIP were not found by the available filename/content search; the derived GAMMA metadata and audit tools in `main` are not substitutes for those original inputs.
- `Hulk-EoR-Offline-USA.zip` was recovered from Library as a separate archive, SHA-256 `95dc6cf2b27443e765e71943d282b9cf31f7b106d2ce0d7648735b29dd8e51c7`. ZIP CRC is clean and all six EoR bank sizes/SHA-256 values match the pinned constants in `ci/stage_hulk_private_eor_pack.py`. The Library folder `HulkNativePC_Data_2026-12-28/eor_offline` itself remains empty; that does not mean the separate archive is missing. Keep all bank bytes private and do not commit them to public `main`.
- The previously unresolved `DrawIndexedVerticesUP` evidence was checked against the recovered USA `mapped.bin` and PData. Address `0x8288DE90` owns a bounded PData function range `0x8288DE90..0x8288DF30`; its disassembly looks like an internal pushbuffer/command-record writer and has no direct BL callsite in the mapped image. That is not yet proof of the public XDK UP Draw ABI or of `r11` being the vertex stride. `source_r11` remains preserved as provenance only, and `ValidateOriginalTimelineImpl` must keep UP geometry fail-closed until the caller/producer ABI and replay contract are established.
- These changes do not close the product gates below: no standalone WinMain/game loop, no source-owned world/scene-to-Draw producer, no authentic Vulkan gameplay Present, no complete worker/Havok world/solver, no end-to-end UI/input/audio/save, no zero-Xbox standalone PE audit, and no playable release/launch acceptance.

## Recovered Library evidence reconciliation — 2026-12-29

- The Library handoff Hulk_NativePC_Handoff_2026-11-22.md records 5,194 authenticated original Xenos shader identities (2,597 VS + 2,597 PS), 2,597 PDB-correlated VS/PS technique pairs, 233 indexed ShaderEffects, and four private metadata sidecars. These are source/metadata coverage facts, not proof of an independently rendered game frame.
- The archived runtime log incredible_hulk_018.log (2026-11-30) reports verified private SPIR-V blobs=5194/5194, but in the same session it reports live guest XDK ShaderObject header ownership not yet proven, live engine Draw ownership and Vulkan not enabled, driver_PSO=false, and Host rendering off (sync only). Therefore this is evidence of a complete private blob set being recognized by that transitional guest-based run; it is not evidence of native pipeline creation, live shader binding, or a NativePC gameplay renderer. Do not repeat the older blanket statement that there were necessarily zero SPIR-V blobs; distinguish blob inventory/load from validated compilation provenance, native PSO creation and live Draw use.
- The Library dataset comparison Hulk_Datasets_PC_Xbox360_comparison.md records three matched resource IDs: _app_ (PC 4,791,770 bytes; Xbox 5,580,632 packed bytes), _engine_ (52,692; 838,731), and _shader_effects_ (142,871; 1,294,617). It reports 36 PC top-level effects versus 233 Xbox effects and different endian, texture-ID prefixes and shader-model metadata. The Xbox _app_ decoder inspected 320 blocks but left a 6,012-byte tail unresolved. These are historical comparison results, not permission to substitute PC runtime structures or claim the Dataset archive fully decoded.
- Keep the original USA ARC/IND runtime path canonical. Converted HPK/DDS is only an optional offline cache. Never publish private XEX/XEXP, original ARC/IND, Xenos shader payloads, derived private HLSL/SPIR-V, or full private GPU traces in this public source repository.
- The Project GAMMA importer is a SHA-pinned metadata-only parser with explicit matched/parent-emitted/draft/open/library/jump-stub categories, unique/non-overlapping 32-bit function intervals, validated callsite addresses and source-member path/presence checks. It does not extract/read source bodies or import GAMMA build-specific RVAs. Its fixture regression has passed in Linux source-contract CI. The raw GAMMA source ZIP was not present among the recovered Library inputs inspected in this session; the original USA mapped image/PData were recovered separately and verified.
- `ci/crosswalk_gamma_decomp.py` compares the GAMMA function map with current NativePC symbols, XEX bridge constants, missing functions and indirect-function lists. It reports exact/interior/absent addresses and metadata jump-stub chains without editing the TOMLs. `ci/verify_gamma_stub_targets.py` accepts only matching unlinked PPC immediate branch instructions and fails closed on calls, indirect branches or uncertain hops. Synthetic tests pass. The actual USA mapped image/PData are now restored from Library checkpoint 04 and hash-verified; this does not provide the missing original GAMMA source ZIP or complete a real-image crosswalk of GAMMA candidates.
- The handoff's derived GAMMA index SHA-256 is `0b569e9d0c4fe5fbe04f6a0608cbc4c43f971a90ba940878175d03ceece1bc29`; its 240,991 rows are research metadata, not game-logic completion. The GAMMA source XEX hash differs from NativePC's pinned USA XEX. Verify every candidate against USA instructions, callers, full PPC ABI and data flow before changing NativePC runtime code. Passing importer/crosswalk fixtures does not complete decompilation.
## GAMMA audit tools and latest push validation — 2026-12-29

- Public `main` now contains the GAMMA metadata importer, NativePC address crosswalk, read-only mapped-image branch verifier, regression fixtures and source-gate wiring. The Linux Python source-contract job passed all five scripts, including the two new audit suites.
- GitHub Actions run [#75 / 52597062263](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52597062263) completed successfully: GCC and Clang each built the complete `HULK_NATIVE_CORE_ONLY=ON` graph and passed all 70 registered CTests; GCC ASan/UBSan passed the worker-context, solver-export and job-queue tests (3/3).
- Run #75 used source revision `147963123a3f80feb75392aeef1c127e7195b54b`. It verifies the Linux source-only core and synthetic GAMMA tests only. It does not build the manual Windows Win32/Vulkan graph, produce a game executable, inspect the private mapped image, launch the game or establish gameplay Present. All release blockers below remain open.

## Separate PPC/Havok decompilation checkpoint and toolchain inventory — 2026-12-29

- The latest recovered Library checkpoint for the separate matching/decompilation track is Hulk_Async_Disposal_Checkpoint_241.zip (942 files; archive SHA-256 14354f620615c5cd96352a12133b85022b69ec418aea0ce25295dc65934d6f7c). Its handoff is Hulk_Decomp_SHARED_HANDOFF_241.md. It is a cumulative private research checkpoint, not a NativePC source merge or proof of a native Windows physics engine.
- Checkpoint 241 reconstructs bounded guest-layout allocator paths: the general heap/free-tree/coalescing routines, pool page growth/reclamation, and backend construction/destruction. The final differential suites report 144 cases, 14,740 allocation/free pairs, 1,806 segment allocations/returns and 7,717,269 PPC instructions across GCC/Clang ASan/UBSan runs. The handoff explicitly leaves the concrete page provider, OS allocation boundary, pressure callbacks, real OS TLS/thread initialization, collision agents, contact/constraint callbacks, remaining world opcodes, Windows x64 ABI and NativePC integration open. These guest addresses/layouts must not be copied into native runtime code as host pointers or treated as a completed Havok implementation.
- The same cumulative decompilation handoff series includes checkpoints 225–241 under the private Library folder /Hulk_Decomp_Checkpoints. Continue from 241 and its exact parent hashes; do not replay or recount earlier 225–240 results. Its matching/decompilation research is a separate track from the public NativePC port and the original PC2008 bridge.
- The recovered Hulk-Toolchain-Handoff.zip was inspected. It contains restore.sh, activate.sh, SHA256SUMS, README and test logs—not the 16 referenced binary tool archives. The manifest covers Capstone 5.0.6, LIEF, pefile, Unicorn 2.1.4, Z3, glslang, SPIRV-Cross, SPIRV-Tools, DXC, LLVM-MinGW, ccache, sccache, PowerShell 7.6.6 and three Ghidra 12.1.4 archive parts. The README records successful synthetic tool smoke tests, but also records that the bundled LLVM-MinGW/clang builds lack the PowerPC64 target. Do not claim the complete toolchain is installed in a fresh runtime merely because the handoff ZIP exists; restore.sh requires the separate 16 inputs and verifies their SHA-256 first.
- The Library folder `HulkNativePC_Data_2026-12-28/eor_offline` itself lists no files, but a separate `Hulk-EoR-Offline-USA.zip` archive is present and has now passed CRC plus all six pinned size/SHA checks. The archive has been materialized locally for inspection only; its proprietary bank bytes stay out of public `main`.
## Earlier verification after commit 5a8fc2d — 2026-12-29

- Commit [5a8fc2d42b47d9f9256fbff6092b7bf0e39c6ab7](https://github.com/AD010/Hulk-NativePC-Source/commit/5a8fc2d42b47d9f9256fbff6092b7bf0e39c6ab7) strengthens `ci/eor_native_havok_solver_export_test.cpp`: the unsupported friction schema is now placed after a valid bilateral row, verifying that late schema rejection does not partially write the earlier row's result bytes.
- Native Havok core workflow run [#43 / 52576520072](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52576520072) completed successfully. GCC and Clang each built the full `HULK_NATIVE_CORE_ONLY=ON` graph and passed all 70 registered CTests. GCC ASan/UBSan built and passed the worker-context, solver-export and job-queue tests (3/3).
- This verifies the Linux source-only native core and the regression above. It does **not** verify the Win32/Vulkan host graph, Windows build, standalone PE, game launch, original-scene rendering, gameplay Present, physics integration or release package. All release blockers below remain open until separately demonstrated.

# Current blocker snapshot — 2026-12-29 (USA Dataset index gate + Havok/MOPP corpus replay)

## Latest source-only native core verification — 2026-12-29

- Source revision `a6e56408b5e671412d7e5f9a6ce8a6f0aa2464c5`, GitHub Actions run #24 / [52556115791](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52556115791): the full `HULK_NATIVE_CORE_ONLY=ON` CMake graph built under both GCC and Clang and all 69 registered CTests passed under each compiler. The separate GCC ASan/UBSan worker/job-pop regression job also passed.
- This was a Linux source-only CPU/core build. It does not configure the Win32/Vulkan host graph, build the original-archive Vulkan runtime, produce `incredible_hulk.exe`, establish a gameplay frame or certify a playable release. The last recorded Windows host validation remains the older run documented below.


## Interim direct XEXRecomp gameplay-test candidate — 2026-12-28

- The single manual Windows workflow has a separate `native_recomp_candidate` target alongside `native_host` and `pc2008_asi`.
- It uses the direct pinned `TGP482/Xbox360XEXRecomp` integration with the existing NativePort EoR Vulkan host; it does not use ReXGlue.
- It embeds/executes authenticated USA PPC code and Xbox XAM/XDK/kernel compatibility. Its private QA ZIP is marked `xexrecomp_usa_qa_candidate`, with `zero_xbox_compatible=false` and `gameplay_certified=false`. The final NativePC gate remains fail-closed.
- It ships no loose XEX or original ARC/IND files. The original USA game-data installation remains external; EoR banks are fingerprint-checked and bundled.
- Source configuration is restored and manual-only on current `main`. The native host build is verified on production source revision `48409e741ebf9f8190cd9b48ef7d999012549276`; the separate XEXRecomp candidate run `52399591663` is in progress on `119fc6b8edf3272260e7432eb49c1acaaa85fccf`. Neither result establishes an EXE launch or gameplay Present.

- Current public `main` continues to preserve the original USA IND/ARC source-integration checkpoint `4569cf80038a709a27babd440ef9e9626e95e09c`; subsequent commits preserve it and align the zero-Xbox host build.
- History consolidation commit `023e409f4279628404cb3445826dcab9141718ed` preserves all 33 historical non-main branch tips in the `main` ancestry graph. No branch-specific commit history was discarded.
- The canonical installed game-data source remains the authenticated USA `INDEX.IND`, `MODELS.ARC`, `TEXTURES.ARC`, and `TEXSTREAMS.ARC` family. The runtime checks the indexed counts (4,174 / 6,669 / 5,836) and all archive coverage before starting its model worker or Vulkan resources. HPK/DDS remains an optional offline cache.
- A new zero-guest `hulk_eor_native_pc_archive_runtime` target now owns the original-archive model source, NativeWorldStream worker, native Vulkan mesh uploader, and original archive texture residency. It is part of the `native_host` compile graph. It is not a game executable and does not generate scene placements, material bindings, Draw commands or Present. Its texture-residency admission distinguishes proven 2D/array/1D mip layouts from linear standalone inline USA cube textures. The runtime holds the Vulkan immediate context and flushes/waits it before teardown. Public consumers can no longer access the raw mutable NativeWorldStream or mesh uploader; requests pass through the authenticated Models-hash gate, and resident models retain the verified per-surface texture candidate records. The public API exposes read-only strong resident-model references, source-validated retries and proof-gated texture acquisition. The HPK cache and original ARC runtime now link one `hulk_eor_native_mesh_upload_backend` target, with the backend translation unit compiled once.
- World-model requests are checked against the authenticated Models hash set before the asynchronous queue is mutated. Unknown and zero hashes are rejected as a whole batch.
- `NativeHavokFinishDispatcher` now translates all 13 USA FinishJobFunc switch tags (1–13), including CP357 tags 6/11 and CP358/359 tags 4/8/9/10. 32-bit USA addresses resolve only through registered host-owned byte spans. The latest change tightens counter-first paths: tags 1/2/4/7/8/9 map only the four-byte counter while work remains and resolve their extended state span before terminal processing.
- Windows run #1402 / `52398599053` passed on source revision `48409e741ebf9f8190cd9b48ef7d999012549276`: source-gate 11/11, resource-export 4/4 and NativePC host/Havok/archive-runtime CTest 18/18. It compiled the Win32 Vulkan host, native archive runtime, mesh-upload backend and Havok queue test. The host-only ZIP was uploaded to private `AD010/hulk-cloud`, downloaded again and verified: `Hulk-NativePC-Host-Validation-48409e741ebf-52398599053.zip`, SHA-256 `a755dd633dbe2397b3765102ce30deb65f4a7c8d71139d9a40d35cb1ec17df7a`. It contains no playable game executable. This remains the last recorded hosted Windows result; the later 2026-12-29 source commits listed below have not been built on Windows.

## Source changes after the verified Windows checkpoint — 2026-12-29

- The USA Dataset archive owner now retains the authenticated full-index group table. `ReadParsedDatasetResource()` verifies each named group, nested resource ID uniqueness and exact indexed body size before returning the owned document. The corresponding C++ fixture rejects missing groups/IDs, duplicate IDs and extent mismatches. An independent exact-byte scan cross-checked all 71,952 embedded USA Dataset records against `index(1).ind` with zero group/ID/size mismatches.
- Six USA BruceBreakable QuickData class bodies are now decoded into bounded, read-only typed records by `DecodeBruceBreakableQuickData()`: Data, Stage, Particle, AlignedParticle, Pickups and BreakForce. The decoder is wired through `NativeOriginalArcGameRuntime::ReadBruceBreakableQuickDatas()`, added to the zero-Xbox native core source list and its core-only/PC-GPU-only test graph. The local corpus replay decoded all 818 unique BruceBreakable QuickDatas (818 Data / 1,709 Stage / 169 Particle / 798 AlignedParticle / 1,228 Pickups / 174 BreakForce) and matched 2,567 embedded `QuickDatas` occurrences byte-for-byte to the 818 `QUICKDAT.ARC` records, with zero missing IDs or payload mismatches. Synthetic C++ tests cover field decoding, class dispatch, indexed resource links, relocation coverage and malformed extents. This does **not** construct objects, resolve generic `Objects`/owner factories, infer transforms, or create a scene. Commit `cc89412f337a6c22b6a8684cdf7f18843adad106` triggered the source-only CI run currently recorded below; do not count the new C++ test as CI-passed until that run completes.
- The native Havok ingestion path validates the complete `HavokMopps` owner envelope before snapshot admission. The checked-in corpus note records full replay of 4,970 Havoks and 2,918/2,918 MOPPs, with fixup/type-reference inspection; this is serialized-packfile evidence, not native rigid-body construction or solver execution.
- Original EoR PC Settings gained pointer hit testing through authenticated original UI text geometry and binding-independent host MouseLeft delivery. This remains inside the transitional XEX/VM bridge and is not a standalone zero-Xbox UI.
- The USA worker prologue `0x8253DD20` is now represented by `NativeHavokWorkerTaskContextBuilder`. It prepares the exact `0xC8`-byte PPC destination record from the registered worker/source spans, preserves untouched padding bytes and rejects unmapped/overflowing spans before writing. The call-site audit found its sole direct caller at `0x82530A18` in the `0x82530990` worker switch, immediately before the 15-way task dispatch. Its PPC fixture is compared across all output bytes (86 original instructions; expected FNV64 `0x2BEFC5033D486F14`) and the span-core test passes GCC/Clang ASan/UBSan. The wrapper/CMake test has been added, but the newest repository commit has not yet passed a full Windows CTest run. The worker-switch table's index 2 and all out-of-range selectors (>14) share a verified body-free retry branch: `0x82530BD8` sees PPC result `r30` still zero and returns to selector load `0x82530A28`. The NativePC dispatcher reports `NoOperation` for one iteration; this is not terminal task completion, and the surrounding worker loop is still unintegrated. `PrepareAndProcess()` runs the `0x8253DD20` context prologue first when worker memory is available; if that build fails, these body-free fallback selectors still proceed with the original null `r31`, while selectors requiring a task body fail closed.
- Latest source-only validation is Native Havok core run #89 / `52608395254` on source revision `32505c18ad2ea8705f49a78fe59e8b8129a50a83` (the later `fc4e093d7599b972baa1457ea3a19bc65804948b` change is documentation-only): GCC and Clang each passed all 71 registered CTests; the Python source/Windows source-gate job passed; GCC ASan/UBSan passed 4/4. This includes the BruceBreakable QuickData decoder and the source changes made after run #75.
- Run #89 is Linux `HULK_NATIVE_CORE_ONLY=ON` validation, not a Win32/Vulkan host build. The manual-only Windows workflow record #1414 had zero jobs. The last actual hosted Windows success remains #1402 on `48409e741ebf9f8190cd9b48ef7d999012549276`, with host/resource/CPU tests only and no standalone EXE or gameplay acceptance.

## Still open — release blockers

1. No standalone NativePC `incredible_hulk.exe`, native WinMain, application lifecycle, message loop or shutdown target.
2. The 14 USA Havok worker task bodies and their transitive helper graphs are not implemented as a complete Win64 worker pipeline. The exact common context-construction prologue `0x8253DD20` is ported. `PrepareAndProcess` runs this prologue before the switch, including selector 2 and out-of-range values. If context construction fails, those body-free fallbacks still take the PPC zero/retry route; selectors that call task bodies are rejected rather than dereferencing a null context. The bounded subtype-1 accumulator path, subtype-7 selector path and selector-10 solver-export path are connected to the native dispatcher. Selector 10 currently supports header/goto/result-shift control records and type-5 1D-bilateral rows only; the row's result bytes were compared against the original PPC helper fixture. Other Jacobian schema types (including friction, motors, limits and contact rows), the remaining worker bodies, their helper graphs, scheduler publication and root/worker lifetime integration remain open.
3. No integrated native worker/TLS/scheduler ownership, full `hkpWorld`, entities/islands, broadphase, collision, constraints, solver, destruction or fixed-step gameplay lifecycle.
4. No independent PC-native world/scene-to-Draw producer. The active original EoR bridge still consumes XDK-captured Draw provenance; the new archive runtime supplies verified models/textures but does not invent scene placements or material passes.
5. No game loop consuming the authenticated archive runtime and submitting a source-owned Vulkan frame. No first authentic gameplay Present is established.
6. Game UI/HUD, keyboard/mouse and camera, animation, audio routing and PC-native save/load are not integrated end-to-end into a standalone runtime.
7. No final standalone PE and dependency/content audit proves there is no embedded PPC/XEX image, XDK/XAM/XboxKrnl, ReXGlue, Xenos/PM4/EDRAM or Xbox CPU/GPU runtime.
8. No authentic gameplay frame, controls/physics/audio/save-reload test or sustained Windows stability acceptance.

There remains exactly one Windows workflow YAML and it is manual-dispatch-only. Its three targets are `native_host` (zero-guest Win64/Vulkan host/resource/CPU validation; private host-validation ZIP only, no game EXE or playable ZIP), `pc2008_asi` (separate original x86/D3D9 bridge), and `native_recomp_candidate` (explicit transitional XEXRecomp/PPC QA, not zero-Xbox and not a retail build). There is no push/PR build trigger. `ci/build_hulk_nativepc_direct.ps1` is gated by `-AllowTransitionalXexGuest` and must remain outside the NativePC retail path. The December 28 CMake configure diagnostics were corrected and the XEXRecomp builder now emits bounded per-command start/completion/failure markers. Candidate run `52399591663` on `119fc6b8edf3272260e7432eb49c1acaaa85fccf` is testing that transitional path; its build/package/launch status must be checked separately.

Do not label the host build, native archive runtime, FinishJob dispatcher, converted assets or isolated CPU tests a completed/playable port.

---

# Historical blocker snapshot — 2026-12-26 (CP356 tag13)

This section supersedes stale blocker wording below. Public `main`: `f789a60da4da81c99ae1d17d4853fe755c6f3445`. Windows run #1288 / [51958131670](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51958131670) passed on that exact HEAD: no-XEX policy, Windows host/package build, and 10/10 CTest.

## Closed or advanced

- Active NativePC CI remains separated from XEX/PPC guest execution; the retired XEX builder stays fail-closed.
- Host Win32/Vulkan and converted-package NativePC GPU libraries compile on Windows.
- AOT shader package partial-coverage gate has a live fixture; package tests pass. The private 5,194-module bank and metadata sidecars were independently validated.
- The USA source index and MODELS/TEXTURES/TEXSTREA archives are hash-pinned and all 16,679 indexed byte ranges are in bounds.
- CP356 FinishJobFunc subset now supports tags 1/2/3/5/7/12/13, with tag13 publishing tag14 through the native queue. Windows CTest 10/10 passed.

## FinishJobFunc state at that historical checkpoint

- Tag4: inline tag5 publication plus callback-r6-dependent choice of tag6/tag7; no guessed r6 default.
- Tag6: callback byte and associated state-owner semantics.
- Tags8/9: pointer/counter-gated continuation records.
- Tag10: linked-list cleanup/state mutation.
- Tag11: batch counter uses ceil(record+0x24 / 128), optional tag12 construction and a +0x28 discriminator/pointer whose source provenance is not fully proven.
- The 32-bit USA address map is only a checked bridge over explicitly registered host-owned byte spans; actual world/scheduler state object creation and lifetime are not integrated.
- 14 USA worker task bodies and their transitive helper graph are still not translated into a complete Win64 worker pipeline.

## Remaining product blockers

1. No standalone `incredible_hulk.exe`, native WinMain, lifecycle, message loop or shutdown path.
2. No complete x64 game CPU/engine implementation.
3. The Win32/Vulkan host remains a library; no independent PC-native scene/frame producer is connected to live game state.
4. Source archives are authenticated, but full USA asset export has not been executed and normalized runtime packages are not connected to the world renderer.
5. No integrated hkpWorld/entity/island/solver/broadphase/collision/destruction lifecycle.
6. No fully integrated original game UI/HUD, keyboard/mouse/camera, animation, audio, PC save/load.
7. No final standalone PE and dependency/module closure audit proving zero PPC/XEX/ReX/XDK/XAM/XboxKrnl/Xenos/PM4/EDRAM.
8. No first authentic gameplay frame or end-to-end gameplay/save/reload acceptance.

Do not label the current host/test build a release or an official-remaster-level product.

---

# Superseding NativePC status — 2026-12-26 (CP356 merged)

PR #12 is merged into public `main` as `e3cbab12d6e452564332d7dc8f8bdd99edcdc226`. Its Windows PR run #1261 / [51939869443](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51939869443) passed the Win64/Vulkan host build, converted-package GPU library, package integrity test and eight Havok CTests.

## NativePC no-XEX gate

- Active workflow contains no USA XEX download, staging, XEXRecomp invocation or guest execution.
- The former fail-closed `ci/build_hulk_nativepc_direct.ps1` stub has been removed. No standalone game-EXE builder currently exists; keep the remaining transitional `native_port/BUILD_WINDOWS.ps1` out of product CI.
- Original PC2008 ASI remains separate.
- No game EXE/runtime ZIP exists as a deliverable from this host-validation workflow.

## Native Havok progress

- CP355 VMX arithmetic translation and exact-bit tests are in public source. Windows run #1236 / [51937083867](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51937083867) passed all eight Havok CTests.
- CP356 FinishJobFunc code now handles tags 3, 5, 7 and 12 through explicit registered USA-address-to-host-span mapping. Tag3 produces tag4; tag7 produces tag8 at its source-verified terminal transition; tag5 decrements its mapped BE32 counter; tag12 is no-output.
- Unsupported tags are rejected with active-job count unchanged. This is deliberately safer than dispatching unknown states into incomplete code.

## Remaining Havok blockers

- Tag1/2 in-place tag4 rewrite and callback mutation ABI.
- Tag4's inline tag5 push and its primary tag6/tag7 selection.
- Tag6's r6 byte/state update.
- Tag8/9 continuation gates, tag10 cleanup, tag11 chunk counter and tag13 pointer/counter flow.
- Tag11 +0x28 source producer remains unresolved; do not guess.
- Host mappings do not yet represent all real state owner objects or their lifetime/ownership.
- All 14 CPU worker bodies and transitive helpers are not implemented as Win64.
- No integrated hkpWorld, solver, broadphase, collision, constraints, destruction, fixed-step worker/barrier or playable physics loop.

## Remaining product blockers

1. Standalone Win64 entry point, window/event loop, game lifecycle and shutdown.
2. Full recovered and implemented native gameplay/engine CPU logic.
3. PC-native scene/frame submission path independent of XDK Draw/Present capture; current Vulkan target is a host library, not a complete scene renderer.
4. Authenticate/export the full retail asset set, connect runtime package loader, resolve materials/animation/world/UI and prove actual texture residency in gameplay.
5. Integrate complete Havok state, workers and physics side effects.
6. Native keyboard/mouse controls, camera, menu/HUD/settings, animation, audio and PC save/load.
7. Audit actual standalone PE/module closure for no PPC/XEX/ReX/XDK/XAM/XboxKrnl/Xenos/PM4/EDRAM/archive runtime.
8. Launch authentic assets and verify first game scene, play, physics, audio, save/reload and sustained stability.

Do not report this project as an official-remaster-level finished PC game until those gates pass.

---

# Known blockers and unverified acceptance gates

**Snapshot:** 2026-12-21. This list is conservative. Re-check source, private checkpoints and current run evidence before modifying anything; do not assume every older blocker is still present unchanged.

## NativePC XEX recomp / EoR Vulkan

### USA guest import resolution — 2026-12-21 startup log

The supplied log reports 274 bound and 38 missing function imports (34 `xam.xex`, 4 `xboxkrnl.exe`). The exact ordinal list, secondary name crosswalk, boot timeline and unknowns are recorded in [BUILD_LOG_2026-12-21.md](native_port/analysis/BUILD_LOG_2026-12-21.md).

Private CP271/CP272 evidence already exists in `AD010/hulk-cloud`: CP271 measured 312 function thunks and 1,502 direct relative PPC `BL` callsites; CP272 identified missing SDK HLE registrations and the MissingStub trap behavior if a missing import is reached. Eight of the currently logged missing XAM imports have direct `BL` evidence (11 callsites total): `0x135`, `0x1D7`, `0x217`, `0x218`, `0x2C3`, `0x2CA`, `0x2F5`, `0x30A`. The four missing kernel ordinals are not listed in that direct-`BL` inventory, but CP271 excludes indirect calls, function pointers, tail branches and data-driven dispatch; they cannot be called unused.

The supplied log itself does **not** contain a `ppc_trap`, exception, process exit code or explicit crash reason. It ends after guest threads start and USA archives open. Therefore unresolved imports are a confirmed compatibility gap, but not a proven explanation for the next failure. The direct CMake import audit is report-only because it omits `--require-zero`; after the USA APIs are implemented correctly, this must become a fail-closed release gate. The pinned XEXRecomp resolver assigns a MissingStub that traps/aborts if called. Reuse the private CP271/CP272/CP273/CP282 checkpoints; do not re-extract the XEX or add no-op exports.
 

- A successful Windows build and source-free ZIP do not yet establish a complete authentic EoR in-game frame or a playable retail runtime.
- The complete Draw/material/shader/texture/depth/blend/resolve/Present path must be demonstrated with authentic game resources and a captured scene.
- Transitional guest/runtime dependencies and XDK service boundaries require source-level inventory and replacement/verification. Do not assume build success proves they are gone.
- Native Havok world/solver/root-thread TLS integration remains unverified in the December 21 provider research notes.
- PC-native menu, keyboard/mouse, display/Alt+Tab, audio, saves and final dependency/package acceptance must be tested as actual integrated game behavior, not inferred from source or tests.
- The earlier Vulkan `VK_ERROR_INCOMPATIBLE_DRIVER`, shader rejection, black-screen/partial-title and render-target issues are historical reports. Verify whether each reproduces on the exact current build before treating it as an active defect.


### Direct-path source audit additions (2026-12-21)

The exact call sites and evidence boundaries are in [DIRECT_RUNTIME_AUDIT_2026-12-21.md](native_port/analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md). Specifically:

- The planner's successful-Present target-content history has no runtime capture/reuse call sites in the direct EoR owner paths.
- Direct CMake links the FMOD/XMA compatibility adapter, but the FMOD update service is initialized only from a legacy setup path; direct-host activation/update hooks are not established.
- The root Havok provider is tested, but native world/solver/root-thread TLS are not installed as gameplay physics.
- PC Settings helpers/regressions are not connected to a live direct guest frame/input callback.
- Keyboard/Raw Input and PC prompt switching are connected. Mouse-to-camera is still Xbox right-stick emulation with hard-coded sensitivity, not a certified USA camera ABI.
- USA SDK save redirection is present, but a real current-build save/reload cycle has not been observed.

Do not treat these source findings as a proven cause of the most recent unlaunched EXE. The user-supplied log now confirms early manual startup and guest thread creation, but it still has no first-frame record, executable hash or process exit/exception. The later termination point remains untriaged.

## Original PC2008 bridge

- This is a separate Win32/x86/D3D9 product path. Offline resource cataloging, archive matching and candidate conversions do not equal a live asset replacement.
- Verify Xbox-derived model, texture, material, shader, Havok and effect integration in the actual PC executable without mixing incompatible formats or ABIs.
- Keep PC keyboard/mouse prompts and PC runtime behavior. Do not inject PPC/XDK layouts or raw Xenos shaders into the x86 process.
- The PC bridge resume and private archive inventory are authoritative for current per-resource progress; older counters are not current completion percentages.

## Decompilation and matching

- No defensible overall decompilation completion percentage is established here.
- Function-level evidence must be tied to USA addresses, exact image identity, ABI/data-flow and regression/integration tests.
- Static analysis and synthetic probes are not substitutes for game-runtime integration.

## Release acceptance

No final acceptance claim until the exact package is audited for runtime dependencies and proprietary inputs, then launched and validated in authentic gameplay across rendering, input/menu, display, physics, audio, saves and stability.


## Superseding verification — 2026-12-23, Build #982

The exact early AV-pack termination path identified in private CP322 is now patched in the pinned XAM SDK integration: NativePC's `XGetAVPack` returns `8` (digital HDMI), which is accepted by the USA startup gate. The previous SDK default `1` was rejected and led the title to call `XamLoaderTerminateTitle`. Build #982 successfully compiled and packaged this patch. This is a statically verified correction; the build workflow did not launch the executable, so a new user-run log is still required before calling the black-window exit fixed in practice.

The following are still active final-acceptance blockers, not historical defects presumed fixed:

- **Xbox independence:** the EXE still embeds the USA PPC image as `HULK_PC_GUEST_IMAGE`; `hulk_builtin_guest_image.cpp` loads it from the PE resource. CMake still fetches pinned `TGP482/Xbox360XEXRecomp`; runtime execution uses recompiled PPC guest code and XDK/XAM/kernel compatibility. The ZIP has no loose XEX, but the executable is not independent of Xbox execution/runtime architecture.
- **First authentic frame:** no current-revision launch evidence proves an original guest Draw, completed EoR render path, or successful Vulkan Present. Build #982 is compile/package-only.
- **Guest API coverage:** the last supplied startup log reported 38 unresolved XAM/kernel import slots. It did not prove that a particular slot was called or that one caused the termination. Reuse CP271/CP272/CP273/CP282; don't add no-op exports. Build #982 did not produce a new runtime import trace.
- **Gameplay integration:** native Havok world/solver/TLS/job integration, live original scene rendering, PC settings/menu and camera controls, complete guest-free audio, and a full Documents save/reload cycle remain unverified or incomplete.
- **Assets:** converted archive coverage and package-generation tests do not prove every model, material, effect, animation, collision resource and texture is correctly decoded and consumed by the live native renderer.

The latest verified Windows package and exact acceptance boundaries are recorded in [BUILD_STATUS.md](BUILD_STATUS.md), with run [Build #982](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51438610654). Do not mark the project complete or remove the current guest runtime until equivalent native Win64 implementations replace the guest services/logic and all runtime acceptance gates pass.
