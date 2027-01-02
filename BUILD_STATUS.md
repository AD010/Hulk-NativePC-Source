# Latest verified NativePC host build and source integration — 2027-01-02

This section supersedes the earlier Jan 2 status entries below. The evidence distinguishes the last fully passing Windows revision from the newer pending main revision. This is **not** a completed playable game.

## Latest completed Windows validation

- GitHub Actions run [#2139 / 53278822433](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/53278822433) completed successfully for exact source commit `d97f084097c6185297207fd9dc41905a1b29c8f6`.
- Windows zero-Xbox source gate and canonical source preflight passed. Pinned DiligentCore and all recursive submodules were verified; the authenticated USA class catalog was generated; corrected CP382/CP383 static evidence was uploaded to private `AD010/hulk-cloud` and downloaded back with SHA verification.
- Native Win32/Vulkan host, package-GPU path, archive/Dataset/Havok targets, and the NativePC CPU regression targets compiled successfully.
- CTest: core source preflight **23/23**, resource export **4/4**, and NativePC host/CPU suite **26/26**. No test failures.
- Private host-validation ZIP: **61 files / 12,234,242 bytes**, uploaded only to `AD010/hulk-cloud`, downloaded and reverified against its manifest:
  - Asset: `Hulk-NativePC-Host-Validation-d97f084097c6-53278822433.zip`
  - SHA-256: `4f7a0f14e11772c559c9a3e84dd744759fa2fd0aeded046a5c959884fa6cbbcf`
- The ZIP is host/GPU-library validation output, not a game release. The workflow explicitly produces **no standalone game EXE**; no game process launch, scene frame, RenderDoc capture or playthrough is claimed.

## Implemented source-owned Dataset asset batch

The public `main` now has one session entry point, `NativePcGameSession::LoadKnownDatasetAssetBatch()`, for the asset sources whose schemas are currently admitted.

- It reads the exact USA Dataset envelope once and chooses the parser by the source `mode`: mode 2 uses the reference-only owner-list parser; modes 0/1 create and validate a named-group document; modes 3+ return no admitted references.
- For mode 2, owner references resolve against the matching authenticated USA `INDEX.IND` groups and only the `Models` group is queued.
- For named-group modes, direct `Models` records are matched to the unique USA `Models` index group; source body ranges and extents are checked against the owned Dataset bytes.
- The six audited BruceBreakable QuickData classes are decoded from the same document. Their outer QuickDatas hashes and byte extents are rechecked against `QuickDatas`; only their known `stage.model` values are admitted as model references.
- The same typed QuickData records yield separate `Havoks` and `HavokMopps` references. Their nested serialized Havok images and source-finish sidecar plans are loaded from that same Dataset document. The finish-state accumulator is committed only if the entire nested-image batch loads successfully.
- Model hashes are deduplicated in stable first-seen order and queued to the existing asynchronous original ARC model stream once, after the complete batch has passed validation.
- The returned `NativePcDatasetAssetBatch` carries model resource hashes and serialized Havok images/sidecar plans. It does **not** instantiate a live `hkpWorld`, collision objects, entity placements or transforms.

The combined prefetch is covered by the Dataset resolver/collector regression tests and by a native runtime link test for the new session entry point. A later hardening pass now validates each relevant `Models` and `QuickDatas` INDEX group for a unique case-insensitive name, sorted hashes, nonzero identities, no duplicates and zero reserved fields before any `lower_bound` lookup. Negative tests cover ambiguous, unsorted and duplicate groups.

## Latest source tip still awaiting its own Windows result

- Current `main` tip: `ea963838c490dfd06ab07bbb4db9928986685a7e`.
- Run [#2141 / 53279067156](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/53279067156) was queued for that exact tip after #2139 completed. It includes the additional sorted/unique INDEX validation and negative tests; no success is claimed for #2141 until its job finishes.
- Run #2139 verifies the one-pass Dataset/model/Havok integration on `d97f084...`; it does not by itself certify the later `ea963838...` index-hardening changes.

## Product acceptance — remaining blockers

There is still **no standalone playable NativePC game executable**. `IncredibleHulkApp` still derives from `rex::ReXApp`; application startup is not an independent Win64 `WinMain`/game-loop composition root. The old XDK source-call observer and guest-driven frame capture remain in the startup/replay path.

The new Dataset batch connects authenticated references to actual ARC model streaming and loads nested serialized Havok images, but it does not create game entities or supply placement transforms, world visibility, gameplay camera or authentic scene Draw ownership. There is still no independent source-owned gameplay scene producer connected to the Diligent Draw path and no verified standalone gameplay Vulkan Present.

The complete retail Havok worker/task graph, live `hkpWorld`, fixed-step ownership, full collision/constraint solver and destruction gameplay remain incomplete. Full material/pass/constant ownership, rig/palette/skinning and animation are not closed. Menus, native input, audio, saves and shutdown are not integrated into a separate standalone application. No final zero-Xbox game PE/package audit, Windows game launch, RenderDoc gameplay frame or playable level acceptance exists.

The only enabled Windows workflow is the zero-Xbox host-validation path; the legacy XEXRecomp candidate is disabled and not selectable. Green host builds and CPU tests are evidence of working libraries, not evidence of a playable port.

---

# Superseding zero-Xbox NativePC implementation and Windows validation — 2027-01-02

This section supersedes the Jan 2 audit below. It distinguishes the verified Windows host build from the latest source changes that are still awaiting CI. It does **not** claim a completed playable game.

## Verified Windows host build

- GitHub Actions run [#2094 / 53275906897](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/53275906897) completed successfully for commit `1cfc8ac8b3a410af7aa575b70460d045a2332972`.
- Windows source-gate passed, including the single-main/zero-Xbox workflow policy, Python source contracts, and focused C++ preflight tests.
- The pinned DiligentCore checkout and all eight recursive submodules were verified. The authenticated USA class catalog generation succeeded.
- Native Win32/Vulkan host libraries, the package-GPU path and the CPU regression targets compiled successfully.
- CTest results: core source preflight **23/23**, resource-export regressions **4/4**, and native host/CPU regression suite **26/26**.
- A private host-validation archive containing **61 members / 12,163,389 bytes** was created, uploaded only to private `AD010/hulk-cloud`, downloaded again and verified against its manifest and SHA-256:
  - Asset: `Hulk-NativePC-Host-Validation-1cfc8ac8b3a4-53275906897.zip`
  - SHA-256: `4ca6ca6240367a6687b65a838b704a12b092ed15a9ce2867b4266826b00ac416`
- This archive is strictly **host validation output**, not a game package. The target explicitly produces no standalone game EXE. No Windows process launch, gameplay frame, RenderDoc capture or playthrough is implied by this success.

## New source-owned resource integration

The following work is now in the public `main` source line:

- `CollectResolvedDatasetGroupResourceHashes` extracts stable, unique resource identities from one resolved owner group. It preserves source order, ignores null references and rejects unindexed or malformed nonzero references.
- `PrefetchDatasetModelReferences` connects original USA Dataset decoding, reference resolution against the paired authenticated `INDEX.IND`, and the asynchronous original ARC model stream.
- `CollectBruceBreakableModelResourceHashes` extracts the `stage.model` IDs only from the six source-audited BruceBreakable QuickData classes. The collector rejects missing outer resource identities, removes zero stage IDs and deduplicates in source order.
- `PrefetchBruceBreakableModelReferences` connects those typed records to the same original ARC model stream. No QuickData body for an unaudited class is reinterpreted as a BruceBreakable object.
- `PrefetchKnownDatasetModelAssets` now reads one parsed Dataset once and combines the currently admitted sources: direct named `Models` records (where present), mode-2 owner references, and the six typed BruceBreakable `stage.model` fields. Each source is matched to the same authenticated USA index; named-group body extents are checked against the owned Dataset stream; QuickData hashes and byte extents are rechecked against `QuickDatas`; stage model IDs must exist in `Models`. Stable first-seen ordering is retained and the final batch is submitted to the ARC worker once.
- The resolver/collector tests exercise nulls, duplicates, bad totals, missing IDs, bad extents, ambiguous groups, cross-source deduplication and non-reference Dataset modes. The native runtime link test holds relocations to the new session entry points.

Relevant implementation commits include `5644c3e`, `277bf6f`, `cb29da3`, `8a7cc9f`, `2e413e6`, `3e8886c`, `2888f03`, `864a3ff`, `af87b98`, `1cfc8ac`, `30b02a2`, `f2e0ac5`, `cf79f5e`, `18a764c`, `33690f8`, and `cacd6c3`.

## Latest commit and validation boundary

- The current implementation tip before this status update is `cacd6c31b67d00ee91a5178792e82a6928357716`.
- Run [#2106 / 53276622713](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/53276622713) was started for that tip. At the time of this update it was in the source-gate stage; success is not yet claimed for the combined Dataset collector or its newest direct named-group tests.
- The successful run #2094 above validates the earlier `1cfc8ac8...` revision, not the later combined-prefetch changes. Do not merge these two evidence sets into one success claim.

## Product completion boundary — unchanged release blockers

The project still has **no standalone playable NativePC game executable**. `IncredibleHulkApp` still derives from `rex::ReXApp`; the product startup is not an independent Win64 `WinMain`/game-loop composition root. The current XDK source-call observer and guest-driven frame capture remain in the startup/replay path.

The new work connects authenticated asset references to asynchronous model loading; it does not provide entity creation, placements, transforms, scene visibility, gameplay camera or Draw ownership. There is still no source-owned full gameplay scene producer connected to the Diligent Draw path and no verified independent gameplay Vulkan Present.

Havok still lacks the complete retail task graph, live `hkpWorld`, fixed-step ownership, full collision/constraint solver integration and destruction gameplay. Complete model/material/pass/constant ownership, rig/palette/skinning and animation are not closed. Native menus/input, audio, saves and shutdown are not integrated into a separate standalone application. There is no zero-Xbox final game PE/package audit, real Windows game launch, RenderDoc game frame or playable level acceptance.

The zero-Xbox host workflow is the only enabled Windows CI path; the historical XEXRecomp job is disabled and not selectable. A green host build is valuable validation, but it must not be promoted to gameplay acceptance.

---

# Superseding zero-Xbox NativePC audit — 2027-01-02

This section supersedes the older workflow and product-status statements below. It records verified source structure and CI routing, **not** a completed game/runtime.

## Current public source and CI routing

- Current source line remains `AD010/Hulk-NativePC-Source/main`; the Jan 2 CI policy commits are `e9c62663bb1fefcbdc105afd7aa895f04f6ce780` and `e69858e61f1ab84b342ad09e98dee3a850559843`.
- Windows workflow is now named `Hulk NativePC - Zero-Xbox Windows Host Validation`. Pushes to `main` that touch the workflow, `ci/**`, or `native_port/**` route to the `native_host` validation job. Manual dispatch offers only `native_host`.
- The historical `native_recomp_candidate` job is retained in the workflow file for provenance but has `if: false`, is not selectable, and is not a build/release path. The host-only job explicitly reports that it produces no game EXE.
- Push validation run #2061 / `53273053647` was created for commit `e69858e61f1ab84b342ad09e98dee3a850559843`; at the time of this audit it was pending and had no job records yet. No hosted success is claimed.
- `ci/test_hulk_nativepc_zero_xbox_workflow.py` was updated to assert the new host-only push policy and disabled legacy job. A source commit is not evidence that the test passed; the hosted run must prove that.

## Native application boundary confirmed from current source

- `native_port/src/main.cpp` still delegates product startup through `REX_DEFINE_APP(incredible_hulk, IncredibleHulkApp::Create)`; `IncredibleHulkApp` still derives from `rex::ReXApp`. The current product target is not an independent native `WinMain` composition root.
- `native_port/src/eor_win32_startup.cpp` still requires XDK source-call role matches (Draw, UP, render-target, depth, Clear, Resolve, tiling and Present) and enables XDK Draw capture. That is a guest-driven capture/replay startup path, not an independent source-owned game frame.
- The standalone `NativePcWin32Window` is a useful native Win32 foundation (DPI-aware window, Raw Input, keyboard/mouse, resize/fullscreen/focus), and `EorWin32VulkanHost` owns a real Diligent Vulkan device/swapchain and physical Present API. Neither component by itself produces the actual game's scene or Draw calls.
- `NativeSceneSubmission` and `EorNativeFrameExecutor` consume already-validated Draw records. There is no source-owned world/entity/transform/camera producer that fills those records for a playable world.
- `NativePcGameSession` owns the authenticated original USA ARC/IND data and AOT shader/effect/reflection/sampler package on one Vulkan device. Its API explicitly does not generate scene state, resolve complete material/pass ownership, or submit a full game frame.
- `NativeOriginalArcGameRuntime` can read datasets and resolve reference-only owner lists against the exact USA index. Dataset class bodies remain opaque until each class schema is proven. The six typed BruceBreakable QuickData decoders yield read-only serialized fields; they do not construct world entities, placements, transforms, constraints or destruction instances.
- Therefore no native level/world producer, original gameplay camera/input loop, authentic gameplay Draw, or first standalone Vulkan game Present is established.

## Havok boundary confirmed from current source and CP401

- Native host-side memory pools, fixed-region memory contexts, thread-memory helpers, queue rings, worker-context validation, bounded FinishJob/JobPop dispatch pieces, motion accumulator and solver export helpers exist.
- These are bounded primitives/adapters and source-audited candidate paths. They are not the complete retail worker pool/task graph, a live `hkpWorld`, fixed-step begin/simulate/finish ownership, full constraint solving, broad/narrow collision pipeline, entity integration or destruction gameplay.
- Private `AD010/hulk-cloud/main` CP401 commit `511ececb9951a2094d3c22ec382cd545d82950e7` corrected the decompressed XEX basefile runtime address model: `guest_offset = guest_VA - LoadAddress`. This supersedes the erroneous second PE `PointerToRawData` mapping used by CP398/CP399 for interpreting guest runtime bytes. It admits the address model only; Havok semantic/ABI and gameplay admission remain false. Do not repeat XEX extraction.

## Remaining product gates — still release blockers

1. Replace the ReX/PPC application entry and all guest-runtime services with a genuine Win64-native application lifecycle and source-owned game logic. Do not relabel the current host or recompiler executable as the final product.
2. Recover and implement class-specific Dataset/QuickData entity construction, placements, transforms, relationships, streaming and gameplay ownership from verified source evidence. Only then can the runtime request the correct models and QuickData records.
3. Complete source model→mesh→surface→material→texture→VS/PS/effect/pass/constant ownership, rig/palette/skinning, animation and scene ordering. Do not synthesize aliases, shader wrappers, skeleton data or Draws to make coverage counts appear complete.
4. Integrate the complete source-equivalent Havok worker/task/world/solver/collision/constraint/destruction graph and connect it to the actual game fixed-step lifecycle. Existing isolated queue, memory and solver-export tests are not a simulation test.
5. Connect the native scene producer to actual Diligent Draw submission and one real Vulkan Present, without `CompiledSourceCall`, XDK capture, guest memory, Xenos PM4/EDRAM, Xbox services or an embedded PPC image.
6. Complete the original menus/UI navigation, PC keyboard/mouse prompts and rebinding, camera/gameplay input, native audio/music/voice routing, save/load/migration and shutdown/focus handling.
7. On Windows, build the actual standalone x64 game executable/package; audit its PE imports, embedded resources, files and runtime dependency graph for zero Xbox/XEX/PPC; launch it; capture real frames in RenderDoc; play through verified levels including combat, collision and destruction; test pause/menu/audio/save/reload/focus/Alt+Tab and sustained stability.

## Acceptance boundary

At this checkpoint there is **no standalone playable NativePC game executable**, no source-owned original gameplay scene/Draw producer, no verified first gameplay Vulkan Present, no complete Havok world/solver/destruction integration and no Windows gameplay/RenderDoc playthrough. The zero-Xbox host workflow is now the only enabled Windows CI route, but its host validation target is still not the game executable. A green host build or CTest run must not be promoted to gameplay acceptance.

---

# Current NativePC repository state — 2026-12-31

## CP377 correction and current Windows QA boundary

- The one public NativePC source line is `AD010/Hulk-NativePC-Source` on `main`. This correction is based on parent revision `0e189cd2ad4b09c841de888b6dba4a1f132e73a7`; it creates no branch or parallel copy.
- CP377 revalidated the saved USA decrypted PE file image and PData; XEX was not re-extracted. PE `.text` is file-backed at `PointerToRawData=0x1A6600`, while its RVA is `0x1B2000`. Earlier CP363–CP376 code extraction treated RVA as a file offset, moving interpreted bytes to another VA (`+0xBA00`). Of 17 windows, 16 old hashes match the wrong offset and none match the correct `.text` file offset; one CP376 slot-8 digest is itself inconsistent. Previous PPC-reference/native differential results do not verify the claimed retail code.
- Independently retained: USA PE/PData identities; `hkpSphereShape` RTTI and `.rdata` vtable words; `.pdata` extents. Former CP376 callsites `0x824ED2F8` and `0x824F4E34` are `lwz r9,16(r3)` and `addi r7,r1,0xC0`, not calls. Corrected `.text` contains no direct BL to alleged helper `0x824ED338`.
- Production correction: `hkpSphereShape` remains recognized as a serialized class (`0x0795D9FA`, extent `0x20`), but its finish disposition is pending and native sidecar construction is removed. Its original serialized bytes remain preserved; no guessed vptr or finish tag is fabricated.
- Latest Windows candidate before this correction: [#1594 / 52846788869](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52846788869), successful compile/package/private round-trip of the **transitional XEXRecomp + EoR Vulkan QA candidate**. The native-host validation job was skipped (manual-only). No zero-Xbox build, process launch, first game frame or gameplay acceptance is confirmed.
- Still open: standalone WinMain/game loop; native world/simulation logic; independent scene/Draw producer and authentic gameplay Vulkan Present; complete native Havok world/solver/collision/destruction; end-to-end input/UI/audio/save; zero-Xbox PE/dependency audit; playable Windows acceptance.

## Latest USA instruction audit checkpoint — 2026-12-30

- The earlier USA audit checkpoint was based on source tip `4b974de01d6808bc7e38dc4112a76ddb2a61b3b2`. The 2026-12-30 correction commits `911a3ae`, `9278d5d`, `42a8c79`, `534c39e`, `b70d251`, `01e6a1f` and `46a04d9` correct the DE90 call graph, add positive/negative instruction guards and strengthen the Windows PData gate. The pre-correction synthetic suite passed **15/15**; two regression cases were added in this correction, but no hosted or full-suite result has yet been recorded for the revised tests. The owner-local mapped USA image and PData CSV still match their SHA pins and **31,053/31,053** embedded `.pdata` records.
- Exact source identities: mapped USA image SHA-256 `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`; PData CSV SHA-256 `155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a`. The mapped PE `.text` (12,252,451 bytes) and independently extracted ELF32/BE PPC text have identical SHA and were compared byte-for-byte. No private image, PData or EoR bank bytes were committed.
- The authenticated function range `0x8288DE90..0x8288DF30` contains **one** direct PPC `bl`: address `0x8288DE90`, word `0x48003F99`, target `0x82891E28`. The target is not a PData function start; it is an interior `stwx r27,r11,r7` instruction in owner `0x82891C38..0x82891ED4`. The function has no direct BL callers in the scanned USA `.text`.
- Three previously misclassified addresses are exact non-call instructions: `0x8288DED4` word `0x38FE0014` = `addi r7,r30,0x14`; `0x8288DEF0` word `0x390B0200` = `addi r8,r11,0x200`; `0x8288DF1C` word `0x3B000013` = `li r24,0x13`. The source audit now pins the one BL and separately pins these three non-BL words; the manual Windows workflow checks both sets and the PData range.
- The adjacent function `0x8288D950..0x8288DE80` has no direct BL callers in the mapped USA `.text`; `0x8288DED4` is not a call to it. Its outgoing direct calls, including `0x8288D990` and `0x8288DE04` to interior address `0x82891E28`, remain recorded in the JSON audit. This graph does not establish the public XDK `DrawVerticesUP` ABI or a vertex-stride meaning for `r11`.
- Confirmed XDK method coverage remains: `0x8288DF30` = `DrawVertices` (kind 0), `0x8288E318` = `DrawIndexedVertices` (kind 1), and `0x8288D8F8` = `EndVertices` (kind 3); seven direct BL caller/owner pairs were validated for these three methods. Kind 2 `DrawVerticesUP` remains unmapped. Do not alias it to EndVertices or to the DE90 buffer helper. The sampled stored runtime logs report UP=0 only for those captures; they do not prove that UP is never used.
- `0x824D76C8` is a real PData entry with **61 direct BL callers from 43 PData owner functions**. Its body is an open-address hash-table insertion/update with a separate resize/grow helper at `0x824D7AA8`; it is not the EoR segment allocator. `0x824D57A0` is an unconditional no-link branch to this helper (word `0x48001F28`), and `0x824D5798` is a separate leaf `blr`. `0x824D6160/0x824D6168` are interior instructions in PData owner `0x824D6140..0x824D61A0`. CP283–CP325 allocator labels are therefore not accepted as native allocator ABI evidence.
- Havok worker CPU selector is separately source-verified as 0/1 through `0x82530C78 -> 0x82530990 -> 0x8253DD20`; it is distinct from JobPop subtype 0–14. Native builder rejection and regression code is committed and the existing Windows QA script includes `eor_native_havok_worker_context_test`, but those latest C++ changes have not completed a hosted compile/test run.
- The mapped-USA CPU worker loop is now pinned by `ci/audit_usa_havok_worker_dispatch.py`: `0x82530990..0x82530C30`, 15-entry jump table at `0x82530A4C`, 14 direct task-body BL targets (subtype 2 has no executor), all 14 body hashes, and common completion helper `0x828E77E0..0x828E7B80`. Unit tests are in `ci/test_audit_usa_havok_worker_dispatch.py`; the manual Windows workflow now runs both the synthetic tests and the image audit against its restored private mapped USA image. Independent local check against the SHA-pinned mapped image passed all 14 target/body checks plus worker/table/completion hashes. No hosted workflow run for this new gate has been observed.
- This evidence does not mean the worker runtime is ported. The native queue and FinishJob/JobPop adapters cover recovered callback portions, and the native accumulator/subtype-10 export handlers are bounded pieces; the complete 14 task bodies/callees, native OS worker loop/pool owner, live source producers, world/solver and gameplay are still missing. The separate worker-memory callback `0x829770B8` is not proven to be the entrypoint owner for `0x82530990`.
- Current `.github/workflows/hulk-free-windows.yml` remains manual-dispatch-only with only `native_recomp_candidate`, a transitional XEXRecomp/PPC/XDK QA route, not a zero-Xbox NativePC host build. The new PE/PData and UP-edge checks run in that manual path; no hosted run has executed this newest audit step yet.
- Latest full Linux native-core validation is still run #98 / [52616276511](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52616276511), pinned to source/test SHA `9349f63306a9881b9710a31f6461b2b592e3b38c`: GCC **72/72**, Clang **72/72**, Python source contracts passed, GCC ASan/UBSan **4/4**. That result predates the current PData, edge-audit and worker-selector changes and must not be attributed to current HEAD.
- Last hosted Windows host-only success remains #1402 / `52398599053` at `48409e741ebf9f8190cd9b48ef7d999012549276`: source gate 11/11, resource export 4/4, host/Havok/archive runtime 18/18. It produced validation outputs, not a game executable.
- NativePC remains unfinished: no standalone `incredible_hulk.exe`, WinMain/game loop, native world/scene-to-Draw producer, authentic gameplay Vulkan Present, complete Havok world/worker/solver, end-to-end UI/input/audio/save, final zero-Xbox PE/dependency closure, or playable launch acceptance.

## Verified Windows host checkpoint — 2026-12-28

- Run #1402 / GitHub Actions run `52398599053` completed successfully for source revision `48409e741ebf9f8190cd9b48ef7d999012549276`.
- Windows 2022 source-gate CTest: **11/11 passed**; resource-export CTest: **4/4 passed**; NativePC host/Havok/asset runtime CTest: **18/18 passed**.
- The build compiled `hulk_eor_win32_vulkan_host`, `hulk_eor_native_pc_archive_runtime`, the shared native mesh-upload backend, and the CPU Havok job-queue test. The `tag 13 → tag 14` completion path and no-op finish tags were included in the tested queue source.
- Private host-only ZIP: `Hulk-NativePC-Host-Validation-48409e741ebf-52398599053.zip`, 11,088,684 bytes, SHA-256 `a755dd633dbe2397b3765102ce30deb65f4a7c8d71139d9a40d35cb1ec17df7a`. It was uploaded to private `AD010/hulk-cloud`, downloaded again, and passed SHA/manifest/inventory verification.
- This is **not** a game build: the host target does not create `incredible_hulk.exe`, has no independent gameplay scene/Draw producer and makes no launch/gameplay claim. The exact tested revision is recorded above. Subsequent `main` commits now include production Dataset/index, Havok/MOPP ingestion and transitional Settings-input changes; none has a new hosted Windows result.
- The transitional XEXRecomp candidate remains a distinct PPC/Xbox-runtime QA path. Its later run is tracked separately and must not be promoted to a NativePC or retail release.


## Additional source integration — 2026-12-29

- Dataset parser results now pass a source-index identity gate at the native runtime boundary. The complete authenticated USA group table is retained by `OriginalDatasetArchive`; each embedded group/hash/size triple is validated before a document is returned.
- The exact USA archive census found 71,952 embedded records, all mapped to an existing group/hash/size in `index(1).ind`. C++ fixtures cover adversarial missing/duplicate/size-mismatch cases.
- Havok/MOPP owner parsing and packfile inspection are now exercised across 7,888 nested records in the checked-in corpus evidence; MOPP bodies are passed through the source-specific verifier before admission.
- Original EoR PC Settings pointer navigation now uses source-authenticated text geometry, with physical MouseLeft routed independently from gameplay rebinds. This is still a transitional guest-bridge feature.
- The Dataset validator and its adverse-case logic, plus pointer/input helper smoke tests, were compiled and run in isolated local Clang smoke harnesses. These results do not substitute for a complete project build or hosted Windows CTest.

## Interim direct XEXRecomp gameplay-test candidate — 2026-12-28

- The single manual Windows workflow has a separate `native_recomp_candidate` target alongside `native_host` and `pc2008_asi`.
- It uses the direct pinned `TGP482/Xbox360XEXRecomp` integration with the existing NativePort EoR Vulkan host; it does not use ReXGlue.
- It embeds/executes authenticated USA PPC code and Xbox XAM/XDK/kernel compatibility. Its private QA ZIP is marked `xexrecomp_usa_qa_candidate`, with `zero_xbox_compatible=false` and `gameplay_certified=false`. The final NativePC gate remains fail-closed.
- It ships no loose XEX or original ARC/IND files. The original USA game-data installation remains external; EoR banks are fingerprint-checked and bundled.
- Source configuration is restored; no current-HEAD Windows build, EXE launch, or gameplay Present is claimed until the manual job completes.


## Main history and source consolidation

- Canonical branch: `main`; original IND/ARC source integration checkpoint: `4569cf80038a709a27babd440ef9e9626e95e09c`. Later commits retain that source integration, add the zero-guest archive-backed runtime and complete the FinishJob tag translation. The December 28 CMake QA diagnostics corrections are recorded in commits `414f270b01d262e6a39876489382447fed6d3b7b`, `fd98d791fa76a2e4d11adc8e9c85e45c6ec3d09d`, `eb73d551ebfb0413edbb5b47a258e0c59f75fe7f` and `cf7cd0a6d128b64585867b4f96a0529688d12f03`. They set a verified runner-temp working directory, preserve Win32 launch details and split captured CMake stdout/stderr into individual CRLF/LF diagnostic lines. No Windows rerun has verified these corrections.
- History commit `023e409f4279628404cb3445826dcab9141718ed` preserves the previous `main` and all 33 non-main branch heads as parents. Every old branch tip is therefore part of `main`'s reachable history; no unique research commit was discarded.
- The December 25 original IND/ARC migration is now integrated into the active EoR/Vulkan source path. Production CMake links the native archive/texture reader; the live EoR resource bridge opens a coherent USA `INDEX.IND` + `MODELS.ARC` + `TEXTURES.ARC` + `TEXSTREAMS.ARC` family and verifies the indexed coverage/census (4,174 models, 6,669 textures, 5,836 streams).
- HPK/DDS remains an optional offline conversion/cache path. The shipping EoR renderer no longer selects `models.hpk`/`textures.hpk` as its live model and texture provider; the runtime package verifier no longer requires those files.
- The historical branch refs still exist: GitHub reports 34 refs total including `main`. No open PRs remain. All 33 historical tips are ancestors of `main`, but the available GitHub connector has no Delete Ref action, so actual ref deletion remains pending through GitHub's Branches UI.
- `pc2008_mod/` was not modified.

## Validation boundary

- These are committed source changes plus isolated local C++ smoke checks. No new hosted Windows build, full repository CMake build, executable package, game launch or gameplay test was run on this HEAD.
- Earlier Windows run #1376 failed overall in the experimental XEXRecomp QA job; its NativePC host/resource job passed on a preceding source snapshot. That result does not validate the present integration.
- No standalone NativePC application is established: native WinMain/game lifecycle, full gameplay simulation, an independent source-owned scene/Draw producer, complete Havok world/solver/collision/destruction, and authentic game Vulkan Present remain open.
- The active EoR bridge still depends on XDK-captured Draw provenance. Do not label this source integration a completed zero-Xbox runtime or playable port.
- The Windows Release workflow remains manual-dispatch-only. Do not add duplicate workflows or restore push-triggered builds.
- The one workflow YAML currently has three manual targets: `native_host` (zero-guest Win64/Vulkan host/resource/CPU validation; no game executable or playable game ZIP; private host-validation ZIP only), `pc2008_asi` (separate x86/D3D9 bridge), and `native_recomp_candidate` (explicit transitional direct-XEXRecomp QA only).
- `ci/build_hulk_nativepc_direct.ps1` is an explicitly gated research QA builder. It requires `-AllowTransitionalXexGuest`, embeds/executes USA PPC through XEXRecomp and produces a non-zero-Xbox QA candidate; it is not a NativePC or retail builder. The December 28 retry failed at CMake process launch before configure/compilation. The CMake launcher now uses the verified `RUNNER_TEMP` working directory and reports nested Win32 launch diagnostics, but this correction has not yet been run on Windows.
- `native_port/BUILD_WINDOWS.ps1` remains a guarded transitional research builder, not the current game delivery path.
- New source on the current tip adds `hulk_eor_native_pc_archive_runtime`: authenticated USA IND/ARC ownership, asynchronous model streaming, native Diligent mesh upload and source-proven original-texture residency. It is compiled as a library/test target in `native_host`; it does not create a game EXE or submit scene Draw/Present. Texture admission handles source-verified inline cubes separately from mip-plan-backed 2D/array/1D resources. The runtime now retains the immediate Vulkan context and uses `IDeviceContext::WaitForIdle()` to flush and wait before releasing the archive runtime. The public runtime API hides the mutable stream and mesh uploader, validates all requested model hashes against the authenticated `Models` index, and exposes strong resident-model references carrying their original surface/material texture candidate records. The API also exposes failure/retry state only through a second authenticated-hash check. The HPK cache, archive runtime and legacy renderer link the common `hulk_eor_native_mesh_upload_backend` target; `eor_diligent_mesh_buffers.cpp` is declared once in the CMake graph.
- The NativeHavokFinishDispatcher handles all FinishJobFunc tags 1–13. CP358 and CP359 PPC replay evidence is bounded to the handler bodies; tag8's eight Xenon `ld/std` transfers are emulated as exact big-endian memory copies by the verifier. The native dispatcher has matching C++ cases/tests.
- The latest counter-first range correction makes incomplete FinishJob tags 1/2/4/7/8/9 resolve only the four-byte counter; terminal state spans are preflighted before mutation. A new C++ test checks both short mappings and transactional terminal rejection.
None of the archive-runtime, cube-texture, context-shutdown, runtime API encapsulation, surface-candidate retention, shared mesh-backend CMake refactor or counter-range edits on the current HEAD has a new recorded Windows build result. The source/test additions are not claimed as compiled or passing CI until the manual `native_host` workflow runs on this exact tip.

- The dated build and CI entries below are historical snapshots. References in those entries to the former direct builder describe the pre-2026-12-28 state, not a file or runnable target in current `main`.


---

## Earlier verified NativePC continuation — 2026-12-27 (CP357–CP359)

This section supersedes older FinishJob/Havok dispatcher counts below, but does not supersede the product/release boundary.

## Public source and hosted Windows evidence

- Public `main`: `2d63b4359e01298c1518fbfa61fe1f8fcc9f5cc1`.
- GitHub Actions run #1311 / [52071034733](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52071034733) completed successfully on this exact SHA.
- The single hosted Windows 2022 job passed the NativePC source preflight, zero-Xbox CMake policy, Win32/Vulkan configure, NativePC package GPU build and native Havok CPU tests.
- Offline HPK/DDS package regressions: **4/4 passed**.
- Native package/AOT/Havok CTest suite: **11/11 passed**.
- The CI job still explicitly creates **no game EXE, no game ZIP and no release candidate**. This is a Windows source/build/test result, not gameplay acceptance.

## FinishJobFunc dispatcher — all 13 switch tags translated

The public native C++ FinishJob dispatcher now handles the authenticated USA FinishJobFunc switch tags **1 through 13**:

- Tags 1/2: shared counter path, tag-3 continuation or source-proven in-place tag-4 record.
- Tag 3: tag-4 helper output and state-counter transfer.
- Tag 4: primary tag 6 or 7; optionally publishes the inline tag-5 record first. The native queue preserves the original double push-front ordering.
- Tag 5: one-step decrement of the mapped BE32 object counter.
- Tag 6: state byte +0x1C = 1.
- Tag 7: decrement/reload and tag-8 continuation.
- Tag 8: segmented object continuation, tag-8 repeat or tag-9 terminal transition.
- Tag 9: tag-8 normal or tag-11 alternate continuation.
- Tag 10: linked-node update and terminal byte.
- Tag 11: signed size-class test, exact 32-bit block arithmetic, queue-1 tag-12 continuation.
- Tag 12: common no-output return.
- Tag 13: separate +0x28 object handle, decrement and tag-14 continuation.

All 32-bit USA addresses are resolved through explicit caller-owned host memory spans; none is directly cast to a Win64 pointer. C++ regressions exercise state transitions, queue publication, push-front ordering, boundary arithmetic, linked-list effects and out-of-range tag rejection.

## Authenticated USA PPC evidence

The CP357–CP359 replays reuse the same already recovered mapped image; no XEX extraction was repeated.

- Mapped image SHA-256: `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`.
- FinishJobFunc `0x8253DF88..0x8253E6B0` SHA-256: `da09c5f2933feac62b0047211aca3888b809ec00df65890b8ba2b89639d0811b`.
- Switch table `0x8253DFDC..0x8253E010` SHA-256: `f0130998b99374afb7a9be1da3b5356de917c60078803f278eeeae1dfd1ccc7a`.
- CP357 tag-6/tag-11 verifier SHA-256: `ca3bb8fe898ade9e4c7175bc90dca9dce87c65607b7a3a32352fa310d95e25bf`; replay JSON SHA-256: `986c550dffb8e8cf851148fd2e0c7e3d37c04a4e387b30695d51deca887b4601`.
- CP358 tag-4 verifier SHA-256: `d8f6f5175380a2edd8ead2557b9a5ab3c4363a0e7bb1f7b8f5c9ef610b237554`; replay JSON SHA-256: `d0fe2e85f8a7ddf226483de3eb7e24cb4091ccfff8a8a977c1f7a588755e9a30`.
- CP359 tag-8/9/10 verifier SHA-256: `a68e3afd8657634b0be30cf9ba654957fad391d9d12986cf5ff2f6543984257b`; replay JSON SHA-256: `24d2e764b6492190cd0105bd7e02a5a14155fc66dd3acb3a8a5b956456c1a388`.
- CP358/CP359 static reviews and replay JSON are stored in private `AD010/hulk-cloud/main`, under `research/2026-12-27/usa_havok_finish_job_tag4_358/` and `research/2026-12-27/usa_havok_finish_job_tags8_9_10_359/`. The private update is commit `971605029c2eb78956ebd0d6cc713ceed297eae2`.

CP359 tag-8 has eight adjacent Xenon `ld/std` pairs that Unicorn's PPC32 backend cannot execute. Those exact memory-copy instructions were intercepted at their instruction addresses and emulated as 8-byte big-endian transfers; all surrounding PPC32 branch/state instructions executed. The replay stops before the common Xenon PPC64 epilogue. This is bounded instruction evidence, not a complete function or live physics execution.

## Remaining native physics/runtime boundary

The 13-tag FinishJob completion state machine is implemented and has source/queue C++ regression coverage. The recorded Windows run #1311 applies only to its exact tested SHA; the later archive-runtime and counter-range changes have not yet been rebuilt. This does **not** complete the rest of Havok:
- the 15-selector JobPop map has 14 callback targets plus a shared fallback;
- native JobPop callback bodies and their transitive helper side effects remain incomplete;
- the 14 CPU task bodies, worker scheduling/ownership and full completion barrier remain incomplete;
- the native `hkpWorld`, solver, collision/destruction task graph and live fixed-step integration are not complete.

The full NativePC product still has no standalone Windows game EXE, no independent EoR world-to-Draw producer, no verified first native gameplay Present, and no complete runtime asset package install/launch test. Do not represent this CP357–CP359 milestone as a finished game or a release.

---

# Verified continuation — 2026-12-26 (CP356 tag13, AOT + USA source archives)

This section supersedes earlier status snapshots below wherever they conflict. Public `main` at this update: `f789a60da4da81c99ae1d17d4853fe755c6f3445`.

## Latest Windows validation

- Run #1288 / [51958131670](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51958131670) completed successfully on this exact HEAD.
- Win64/Vulkan host and `hulk_eor_native_pc_gpu` built; offline converter/package targets and ten combined AOT/game-data/Havok tests built.
- CTest: **10/10 passed**. This includes the new CP356 tag13 → tag14 direct-dispatch test and queue-publication test, plus eight Havok core regressions.
- The job remains explicitly `no game EXE`: it emits host libraries and test executables only. No `incredible_hulk.exe`, game ZIP, or release candidate was created.

## Historical CP356 FinishJobFunc support — superseded by CP357–CP359 above

Private CP356 pins USA image `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`, PData `155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a`, FinishJobFunc `0x8253DF88..0x8253E6B0` and the 13-entry switch table. Public native dispatcher now handles **7 of 13 tags: 1, 2, 3, 5, 7, 12, 13**.

- Tags 1/2: decrement mapped state counter; on terminal transition emit tag3 or rewrite a host-owned 128-byte copy into tag4 using verified fields.
- Tag3: emit tag4 using the source-proven shared helper fields and counter transfer.
- Tag5: decrement the mapped BE32 counter at object+0x04 by exactly one, including PPC modulo-2^32 behavior.
- Tag7: decrement mapped state+0; on zero emit tag8 and restore the counter from BE16 state+0x7C.
- Tag12: common no-output return.
- Tag13: resolve its independent pointer at record+0x28 through the host address-space map, decrement mapped object+0x04, and on zero emit tag14.
- Every 32-bit USA pointer is resolved through explicit registered host-owned byte regions; no guest address is cast to a Win64 pointer. Null/unmapped/unsupported records fail closed.

At the CP356 historical checkpoint, tags 4, 6, 8, 9, 10 and 11 were unsupported. CP357–CP359 above supersede that list: all FinishJob tags 1–13 now have native translations. The 14 CPU worker bodies and their transitive callees remain incomplete.

## Authenticated original USA source inputs (local verification, not a CI conversion)

A read-only verifier checked the exact Library-sourced USA index and all three original archive files. It parsed the real big-endian IND tables and validated every indexed record range against the corresponding archive file.

- `indexXBOX360.ind`: 534,176 bytes, SHA-256 `46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820`; 26 groups.
- `MODELS.ARC`: 157,919,776 bytes, SHA-256 `dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c`; Models group 4,174 unique records.
- `TEXTURES.ARC`: 351,883,360 bytes, SHA-256 `fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e`; Textures group 6,669 unique records.
- `TEXSTREA.ARC`: 1,330,443,104 bytes, SHA-256 `4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229`; TexStreams group 5,836 unique records.
- Invalid/out-of-range records: **0 across all 16,679 entries**. TEXSTREA was restored byte-for-byte from the supplied split 7z volumes; the full source payload was not normalized or modified.

This authenticates source archive identities and byte ranges only. The Windows CI compiles the offline exporters and package readers, but **the full assets have not been run through those exporters** in the current validation job; no complete `models.hpk`/`textures.hpk` output is claimed.

## AOT shader source package validation (local, private payload not committed)

The existing private `Hulk-EoR-Offline-USA.zip` was verified without repeating source shader extraction. Its bank contains 2,597 vertex + 2,597 fragment SPIR-V modules (5,194 total); all 5,194 passed `spirv-val --target-env vulkan1.1`. The four metadata sidecars HEORMAT2/HEORREF1/HEORSMP1/HEORVRT1 passed stage, digest, pair and sampler closure checks. This proves the shader payload and metadata are structurally valid, not that every Vulkan PSO has been created or bound during live game draws.

## Product boundary — unchanged

There is still no standalone game executable or playable scene. The full Win64 gameplay/engine runtime, independent native scene/frame producer, live model/material/texture binding, all worker tasks and integrated Havok world/solver, UI/input/audio/save lifecycle, real x64 PE/module audit and gameplay acceptance remain incomplete. Do not call the project a finished remaster.

---

# Current status — 2026-12-26, CP356 completion translation

This section supersedes earlier snapshots below.

## Public source and CI

- Public `main`: `4bc0ff13d2740ffc38afd775ea789b56ca6a4633` (PR #13 merged; prior CP356 base `e3cbab12d6e452564332d7dc8f8bdd99edcdc226`).
- The zero-XEX NativePC workflow remains active: it does not download, stage, hash, embed, recompile or execute `default.xex`, does not invoke the retired XEX builder and does not publish a fake game release.
- Run #1261 / [51939869443](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51939869443) passed on PR head `8bbb05e82dda2213f8ef9db1b26be77e2b88b5d2`: Win64/Vulkan host, NativePC package GPU layer, model-to-texture package validation, all eight Havok CPU tests including CP356 tag 3/5/7/12, and post steps.
- PR #12 was squash merged as `e3cbab12d6e452564332d7dc8f8bdd99edcdc226`. Post-merge main run #1262 / [51940408627](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51940408627) also completed successfully on that exact main SHA.
- PR #13 Windows run #1264 / [51941440615](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51941440615) passed all steps on head `cb020d1bcb860b6727a254ace554c306ca6981ed`, including tag1/tag2 counter tests, package validation, Vulkan host build and all eight Havok CTests. PR #13 was squash-merged as `4bc0ff13d2740ffc38afd775ea789b56ca6a4633`.
- Post-merge main run #1265 / [51941948963](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51941948963) is validating that merge SHA; its latest observed state was in progress.
- The most recent independent successful zero-XEX main baseline before this merge is run #1228 / [51936100329](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51936100329).

## CP356 native FinishJobFunc subset now in main

The new source files `native_port/src/eor_havok_native_finish_dispatch.h/.cpp` add:
- a checked mapping from 32-bit USA virtual addresses to caller-owned host byte spans; guest addresses are never cast to native pointers;
- tag 3: emit a high-priority queue-0 tag-4 continuation, copy the source-proven state fields, and transfer the state counter;
- tag 5: subtract one from the mapped BE32 counter at state+0x04, with PPC unsigned wrap semantics;
- tag 7: decrement the mapped BE32 counter at state+0x00; on zero emit a high-priority queue-0 tag-8 continuation and reload from BE16 state+0x7C;
- tag 12: common no-output return;
- unsupported tags and unmapped state addresses fail closed. Queue callback rejection does not decrement active-job count or enqueue partial output.

Regression coverage tests tag 3/5/7/12, byte order, generated continuation metadata/fields, tag-5 wraparound, tag-7 counter reload, unmapped pointers and unsupported tags. Windows run #1261 and post-merge main run #1262 passed all.

**At that CP356 historical revision, public main supported 6 of 13 tags (1, 2, 3, 5, 7, 12)**; CP357–CP359 later completed the FinishJob callback dispatcher:
- tag 1/2 use the source-proven shared counter path: nonzero remainder returns no-output; on zero, signed-positive state+0x74 emits tag3, otherwise a host-owned 128-byte copy is rewritten to tag4 using the verified helper field map;
- tag 4's inline tag-5 publication plus primary tag-6/tag-7 selection is unsupported;
- tag 6's callback byte/state mapping is unsupported;
- tags 8/9, tag10 cleanup, tag11 chunk counter/optional tag12 and tag13 pointer-counter path remain unsupported.
- Tag11 +0x28 producer/provenance is unresolved. No guessed payload copy, synthetic zero or no-op is allowed.
- The caller-owned host memory registration/lifetime is an explicit adapter contract; full scheduler/world object creation has not been supplied.

## Current product boundary — still not a game release

The validated targets remain host libraries and test executables. No standalone `incredible_hulk.exe`, real native game lifecycle, complete x64 game CPU runtime, PC-native scene/frame producer, integrated hkpWorld/solver/collision/destruction loop, authenticated full runtime asset conversion, or playable acceptance exists at this checkpoint. No runtime ZIP or installation candidate was produced.


---

# Follow-up architecture audit — 2026-12-25

This section adds the deeper host-only and Havok integration findings from the Dec-25 continuation. It supersedes no verified source evidence above; it narrows the remaining native-runtime boundary.

## Existing host-only CMake mode is not a game executable

- `HULK_NATIVE_EOR_VULKAN_ONLY=ON` in `native_port/CMakeLists.txt` configures DiligentCore, builds the Win32 Vulkan host, native resource/GPU libraries and regression executables, then returns before the normal game target. It does not create `incredible_hulk.exe`.
- The normal product entry point remains `native_port/src/main.cpp`, which only expands `REX_DEFINE_APP(incredible_hulk, IncredibleHulkApp::Create)`. `IncredibleHulkApp` still derives from `rex::ReXApp` and includes `PPCImageConfig`. Removing the guest therefore requires a new source-level native application entry point and lifecycle, not just changing CMake flags.
- `StartNativeEorHost` in `eor_win32_startup.cpp` requires `CompiledSourceCall(0x82880778)`, `CompiledSourceCall(0x82888C40)` and `CompiledSourceCall(0x8288E318)` to identify guest Present/Clear/Draw calls before it can establish the existing EoR frame path. This is a guest-driven source-capture/replay architecture, not an independent Win64 game loop.
- The current EoR production resource/GPU source sets still compile `eor_xdk_draw_capture.cpp` and `eor_xenos_texture_mips.cpp`. These are further XDK/Xenos-era renderer dependencies to retire or replace in a genuinely zero-Xbox source graph. No claim is made that simply removing those files would preserve a live scene; the guest Draw producer and full scene/timeline owner must be replaced first.

## Havok reverse-engineering and current native implementation boundary

Private CP334–CP340 were re-read against the same pinned mapped USA image (SHA-256 `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`). Do not redo this extraction or reinterpret the older Havok 5.1 mirror over the embedded USA data.

- CP334: separate 15-entry `JobPopFunc` helper table and 13-entry `FinishJobFunc` helper table; these are not the CPU worker task switch.
- CP335: worker loop `0x82530990`, 15 subtype slots, 14 direct CPU task targets; subtype 2 has no direct executor in this switch.
- CP336: worker context uses hkThreadMemory row 10 (256-byte class), with exact setup and observed writes through context +0xC4; public native thread-memory row/TLS helpers do not yet constitute a complete worker loop and context constructor.
- CP337/338: `BUILD_ACCUMULATORS` has an isolated native C++ helper in `eor_havok_motion_accumulator.cpp`, with USA MotionType values 0–9 and sentinel 10 correctly represented. Its test covers current host helper behavior. The isolated helper is not connected to a complete native `hkpWorld`, entity/motion object graph, solver or simulation step; full VMX numeric differential remains open.
- CP339: USA `stepDeltaTime`, begin-step, worker wrapper, queue capacity/add, finish-step and world finalization chain is mapped. No equivalent full Win64 simulation-step orchestration is integrated.
- CP340: 14 task-body extents/hashes and the common 128-byte queue completion/continuation path are verified. Exact task payload layouts and all task-specific callees/side effects are not complete, and none of the 14 worker bodies is integrated as a complete native dispatcher.
- The current `NativeHavokJobQueue` supplies generic rings, worker selectors and callback slots. It is not a completed source-equivalent implementation of the CP334 tables plus CP335 task dispatch and CP340 completion semantics.

Therefore, the exact current state is: some source-verified Havok memory/queue primitives and one isolated accumulator job helper exist; the full USA worker/pool/world/solver step does not. Do not report all 14 jobs as ported, and do not convert any PC2008 graph/resource metric such as 458/818 into NativePC Havok completion.

## Acceptance rule for the next product build

A successful compile of the existing host libraries is not an acceptable next game build. Before a product build can be called zero-Xbox and playable, the source must contain:
1. A non-ReX Win64 application entry point, game loop, lifecycle, input and save/config services.
2. Native scene/world producers and an independent frame/Draw/Present path; no guest PPC callbacks, `CompiledSourceCall`, XDK capture bridge, Xenos/EDRAM/PM4 renderer or Xbox runtime.
3. Runtime-only resource loading from the converted NativePC package family, without required USA IND/ARC/XMA/XDK providers. Offline conversion may consume authenticated original sources, but the installed game's runtime must not.
4. Integrated native animation, collision/destruction, gameplay, camera, UI/menu, audio and the complete Havok world/worker/solver flow.
5. A Windows x64 executable/package that passes the zero-Xbox binary/import/contents gates and is launched through full gameplay acceptance on Windows, including first real frame, physics, sound, save/reload, display/focus and sustained stability.

The Dec-25 CI #1193 result remains a fail-closed block of the transitional XEX builder. Do not pass `-AllowTransitionalXexGuest` or weaken the zero-Xbox gate to obtain a nominally green build. No product build or gameplay pass is claimed by this follow-up audit.
---

# Superseding NativePC audit — 2026-12-25

This section supersedes older build-status statements below wherever the source has advanced. It records the state verified against current `main`; it is a status correction, not a claim that a game build or gameplay test succeeded.

## Revisions and CI

- Public `main` at audit time: `9e3807d694fb843ad02c66150e8823575a79aea2`. The NativePC-relevant callback ABI correction is `69a8ada6e452e77a18e906b52f0a166628badbb8`; later `06f97f5...` and `9e3807d...` commits are separate `pc2008_mod` work and must not be counted as NativePC implementation.
- Private `AD010/hulk-cloud` `main`: `de3a7210a5d1d4c75a0b880ae96680f76355dc50`, containing CP340.
- Windows CI #1192 failed in `eor_native_havok_job_queue_test.cpp` because the test callback narrowed the raw PPC argument to `uint8_t`. Commit `69a8ada...` changes that callback argument to `uint32_t`; on #1193 the source-validation step passed.
- Historical Dec-25 CI #1193 stopped at the then-present direct-builder fail-closed stub before a compiler diagnostic or package was produced. That stub was removed on 2026-12-28 with the stale workflow target; it must not be restored or bypassed. No ZIP, release asset or game executable was produced by #1193.

## Corrected HPK integration status

The Dec-23 statement that HPK files were only conversion artifacts is now stale at the renderer-source level:

- `native_port/src/eor_xdk_hook_bridge.cpp` installs a NativePC package root and constructs production `AutomaticEorResources` from `models.hpk` and `textures.hpk`. Static world geometry is loaded through `NativePcPackageModelSource` / `NativeWorldStream`; texture residency is backed by `NativePcTexturePackage`. A missing/corrupt model package is not permitted to fall back to `MODELS.ARC` for that HPK-backed source stream.
- This does **not** complete the native port or remove the original asset dependency. Startup still resolves the pinned USA `INDEX.IND`; `assets_locator.cpp` still requires original `MODELS.ARC` and `TEXTURES.ARC`; the native FMOD source adapter still reads `FMODPROJ.ARC` and the indexed wave archive. The HPK path therefore coexists with the original archive-backed guest/source path.
- Historical Dec-25 packaging note: that retired direct-builder draft did not stage the optional HPK/DDS cache files before invoking `package_runtime.py`. This is not an active build pipeline; no NativePC ZIP or executable is currently produced.

## Why this is not yet the requested full-native Windows game

- `native_port/recompiler/CMakeLists.txt` still calls `add_xex_image(incredible_hulk default.xex ...)`, builds XEXRecomp/PPC translation, embeds the normalized USA guest image as a PE resource and links `HULK_XEX_RUNTIME` / XDK compatibility layers. A single EXE with no loose `.xex` file is not an Xbox-independent Win64 port.
- The EoR/Vulkan host and HPK decoders are real host-native components, but the game still enters through the translated guest and source-call bridge. A complete source-authenticated live Draw/material/texture/target timeline and first independent EoR Vulkan Present remain unproven. CI compilation and unit tests are not game execution.
- CP340 is a source-boundary map for 14 Havok worker handlers and their common completion protocol. It is not an integrated Win64 Havok world/solver or proof of variable-frame-rate gameplay physics. The PC2008 Retail Bridge `458/818` graph metric and its `818` resources are a separate workstream and must not be used as NativePC completion metrics.

## Required next implementation gates

1. Replace the PPC/XEX guest execution and XDK/XAM/kernel service graph with source-verified Win64 game logic. Do not weaken the zero-Xbox executable audit or enable the transitional guest builder.
2. Establish one coherent original-resource path: preserve the user's original USA ARC/IND data as source where required by the agreed format policy, but remove the current mixed requirement where HPK renderer resources and Xbox-specific archive services are both needed at runtime. Implement and test the native archive/index/audio/UI loaders before removing their source dependencies.
3. Make the build pipeline produce or retrieve authenticated model/texture packages deterministically, stage them explicitly, and prove the package inventory and PE audit on the actual final executable.
4. Integrate the complete Havok scheduler, worker semantics, world and solver from source evidence; then validate real gameplay physics, not just isolated allocation/queue tests.
5. Prove first real game Draw and EoR Vulkan Present, then test gameplay, menu/keyboard/mouse prompts, audio, saves/reload, display/focus/Alt+Tab and sustained stability on Windows.

No XEX extraction, asset extraction, or prior conversion was repeated for this audit.
---

# Superseding Windows build/package — 2026-12-23, Build #982

- Workflow: [51438610654 — Build #982](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51438610654).
- Exact source revision: `c0d261eb0fd8d88ef45050a68ee53cf02a779f25`.
- Result: completed successfully. MSVC/clang-cl x64 configure/build, direct XEXRecomp guest + EoR Vulkan host link, NativePC runtime package audit, package provenance verification and private-release round-trip verification all passed.
- Startup correction included: `XGetAVPack` now returns digital HDMI AVPACK value `8`, one of the exact values accepted by the USA title's early startup gate. The previous XAM SDK default `1` failed that gate and reached `XamLoaderTerminateTitle`. Source-level USA PPC control-flow evidence and the fail-closed patch regression are documented in private checkpoint CP322. This is a correction of the identified early-exit path, not proof of a successful game launch.
- PE deployment audit: no app-local unresolved non-system DLLs and no VC++ Redistributable dependency were reported. This is a DLL import/deployment check, not a gameplay/rendering test.
- Private ZIP: `Hulk-NativePC-Vulkan-PresentFix-c0d261eb0fd8.zip`, 90,004,321 bytes, asset ID `930535153`, SHA-256 `62c7ed6188ed52c6ed2a43ceb8591c01c8b8d10caf4ee0a8977f71921b4c6ccf`.
- The build downloaded the just-uploaded private release asset and compared it byte-for-byte to the locally verified ZIP. No public game release or Actions artifact was created.
- The workflow did **not** execute `incredible_hulk.exe`; there is no new evidence of guest Draw admission, first successful Vulkan Present, gameplay, Havok physics, native menu/input, audio, or save/reload.

## Architecture status — still not final

- The executable still embeds the authenticated USA PPC image as PE resource `HULK_PC_GUEST_IMAGE`; `hulk_builtin_guest_image.cpp` loads it from the EXE.
- The build still fetches the pinned `TGP482/Xbox360XEXRecomp` runtime, generates/dispatches PPC guest code, and retains Xbox kernel/XAM/XDK compatibility interfaces. There are no loose `default.xex` files in the runtime ZIP, but that does **not** make the executable Xbox-independent.
- The host has a standalone Win32/Vulkan window and native Windows packaging; it is still an XEXRecomp guest hosted by a Windows EoR Vulkan layer, not a complete native Win64 reconstruction of the original game logic.
- Do not remove or bypass the guest runtime until the USA game services and game logic used by the title have source-verified Win64 replacements and equivalent integration tests. In particular, the last owner-supplied startup log still reported 38 unresolved imports and ended before the first authentic draw/present; Build #982 did not collect a replacement runtime log.
- Final acceptance remains blocked on a real run of this exact package followed by the full game-path acceptance suite: authentic first frame/Present, scene correctness, gameplay input and PC prompts/menu, camera, correct Havok world/solver at variable frame rate, live audio, save/reload, focus/Alt+Tab, target resolution/HDR, sustained stability, and a binary/package audit proving no embedded Xbox image or runtime dependency.

# Build and packaging status

**Updated:** 2026-12-21, after review of the user-supplied startup log.

## Latest Windows build/package

- Workflow run: [50777161373 — Build #970](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/50777161373).
- Result: completed successfully for the configured Windows compile/package job.
- Build source revision: `1113e2a49c8df9c94c24f71e43f4721c836601b6`. The eight commits between that revision and the previously inspected `098dafe...` main snapshot were documentation-only; no direct C++/CMake/workflow source changes were present in that comparison.
- The workflow authenticated the private USA XEX and EoR/PC UI banks, built the direct XEXRecomp guest with the EoR Vulkan host, checked the package/provenance and delivered the ZIP to the private release.
- **CI did not spawn `incredible_hulk.exe`.** The successful run proves compile/package only, not that the application starts or reaches a game frame.
- No downloadable Actions artifact URL is claimed. The artifact endpoint did not return a downloadable artifact; private release delivery is separate.

## Latest user-supplied executable startup log

The owner supplied `hulk.log`, whose header timestamp is `2026-12-21 12:32:06`. It has no executable SHA-256 or source revision, so it cannot be cryptographically tied to a particular Actions artifact. The log demonstrates that a manually run NativePC executable:

- initialized SDL 3.4.16, native keyboard/Raw Input, and the standalone EoR Vulkan Win32 host;
- resolved the matching USA `INDEX.IND` and opened the main USA ARC resource set;
- loaded the embedded USA guest image, booted title `0x534507F1` at `0x824C6158`, dispatched 244,696 functions and started the title plus two additional guest threads;
- reported 274 bound and **38 unresolved** `xam.xex`/`xboxkrnl.exe` function imports.

The log ends after the additional guest thread starts. It contains no original EoR Draw, first successful Vulkan Present, exception/exit code, crash reason, gameplay, or shutdown record. It shows a successful early startup path, not a completed game launch or proven crash cause.

The direct CMake target's import audit is currently report-only: it invokes `audit_usa_import_surface.py --json` without `--require-zero`. In the pinned XEXRecomp resolver, an unresolved import is bound to `MissingStub`; if guest code calls it, the resolver logs the caller LR and traps/aborts. Build #970 therefore did not prove that all guest imports were implemented, and its successful package must not be treated as such.

Detailed line-by-line interpretation and the 38 ordinal inventory are in [native_port/analysis/BUILD_LOG_2026-12-21.md](native_port/analysis/BUILD_LOG_2026-12-21.md).

## Import research already available

Private `AD010/hulk-cloud` checkpoints must be reused rather than re-extracting the XEX:

- CP271 (`research/2026-12-18/usa_xex_import_inventory_271/`) inventories 312 function thunks and 1,502 direct relative PPC `BL` callsites. It does not count indirect `bctrl`, function pointers, tail branches or data-driven dispatch.
- CP272 (`research/2026-12-18/host_import_coverage_gaps_272/STATIC_REVIEW.md`) identifies missing pinned-runtime HLE export registrations and documents the MissingStub `ppc_trap` behavior if one is reached.
- The intersection with the current log includes eight directly referenced missing XAM functions, with 11 direct callsites. These are not proof that one was invoked during this particular run.
- CP273 and CP282 contain separate caller/register ABI witnesses for related kernel/XAudio services; their exact module/ordinal boundaries must be preserved.

Ordinal names in the report are secondary Xenia crosswalk labels, not original Microsoft symbols. The USA module/ordinal and caller bytes are authoritative.

## Required gates

1. Resolve and verify the 38 missing import boundaries from the existing CP271/CP272 data, including indirect/function-pointer references; implement only complete USA-verified semantics. No empty stubs.
2. Capture the exact executable SHA-256 and complete process termination/exception record for the same run.
3. Prove first authentic guest Draw admission and a successful EoR Vulkan Present.
4. Validate the resulting scene and then menu/input/camera, display/focus, Havok, audio, saves and runtime dependency/package acceptance in gameplay.

A source test, PE/ZIP audit, compile, early process start or thread creation is not a first-frame/gameplay pass.

## Build discipline

- Keep the one existing Windows workflow; do not add parallel workflows or automatic expensive builds.
- Do not dispatch another Release/package job merely to reproduce the startup gap.
- Source/build/workflow edits require the documented source preflight on a supported local/runner environment (Python 3.12, Git, PowerShell 7 and clang++) and must preserve the one-branch `main` policy.


## Superseding Windows build — 2026-12-22, Build #974

- Workflow: [51113975501 — Build #974](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51113975501).
- Result: success. The Windows job completed the source/PowerShell validation, authenticated the private USA inputs, built the direct XEXRecomp guest plus EoR Vulkan host, verified the runtime ZIP and provenance, and uploaded the ZIP to the owner-private release.
- Exact built source revision: `7c106034282bc119165214c577b9e5742f248632` (`fix(nativepc): isolate FMOD hook from renderer override inventory`). That revision contains `native_port/recompiler/src/game/fmod_hooks.cpp` with the PPC call-through wrapper for USA EventSystem update `0x82841DB0`, and the source ownership test checks the capture/original-call/finish ordering.
- Current `main` at this update is `9cd278950a1862fe99359fbacd60a04220ed8fb9`. The GitHub compare from Build #974 to this HEAD reports only documentation changes; no C++/CMake/workflow source files differ. Thus the production source currently on `main` is the same source that built in #974.
- The job's success is Windows compile/package and source-gate evidence. It **did not launch** `incredible_hulk.exe` or record a first guest Draw/Present, gameplay, physics, save/reload or audio playback. The package was delivered to the private release; the Actions artifact endpoint returned no downloadable artifacts.

Build #974 supersedes #970 as the latest verified Windows build/package. It does not alter the known limitation that the executable still uses the embedded XEXRecomp PPC guest and XDK/XAM/kernel compatibility; it is not the final fully native, Xbox-independent game.

## Zero-Xbox architecture audit — 2026-12-23

The deeper packaging/source audit is recorded in [ZERO_XBOX_RUNTIME_EXIT_CRITERIA_2026-12-23.md](native_port/analysis/ZERO_XBOX_RUNTIME_EXIT_CRITERIA_2026-12-23.md). It confirms two additional important distinctions:

- The runtime ZIP omits the original Xbox DATA/ARC/IND files, but the production host still requires a separately installed USA `INDEX.IND` plus matching `MODELS.ARC`/`TEXTURES.ARC` and registers that archive root for the EoR path. Therefore the current build is still dependent on Xbox-format game data at runtime.
- The verified native `models.hpk`/`textures.hpk` outputs are not added by `package_runtime.py`, and the production startup source inspected here does not instantiate `NativePcGameDataCatalog`. Those packages remain conversion artifacts rather than a verified replacement for the original archive-backed live path.

The audit lists subsystem-level exit conditions and explicitly refuses an overall completion percentage. It does not claim an implementation change or gameplay acceptance.


## Zero-Xbox release policy added — 2026-12-23

The existing XEXRecomp executable is now classified explicitly as a **transitional research harness, not a game release**. Its README no longer describes it as NativePC product software.

New fail-closed gate:
- `native_port/recompiler/tools/zero_xbox_gate.py` rejects AMD64 PE files containing known guest/PPC/XEXRecomp/Xbox/XDK/Xenos/EDRAM/PM4 markers.
- Runtime packages must include validated `models.hpk` (`HULKMPK1` v1) and `textures.hpk` (`HULKTPK1` v1); both directory/payload extents are checked.
- Runtime ZIPs reject `.xex/.xbe/.iso/.xiso/.arc/.ind` and original `DATA/`, `assets/`, `xbox/`, and `xbox360/` trees.
- The same gate is run by the package builder, archive verifier, Windows CMake setup tests and the existing Windows workflow's Python regression stage.

This intentionally means the previous #982 archive is **not acceptable as the requested game**. The current transitional executable still contains the guest image and the production source still uses Xbox runtime/resource interfaces, so the new gate should reject it. The converted HPK packages have been validated in offline checkpoints, but are not yet staged into the production runtime path. No later clean NativePC release is claimed.

Relevant run before the latest gate commits: [#995](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51443677206), source revision `0c453fed5722306b80bda4f8bf33213edac5135f`. It was created while the final test and packaging edits were still being committed; re-check the newest run for the final gate revision rather than attributing its result to the current HEAD.
