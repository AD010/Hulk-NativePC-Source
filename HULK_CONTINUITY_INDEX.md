## CP382 continuation update — 2026-12-31 (owner-registry PPC source quarantined)

- Current public NativePC main at this update: 9748c91c089db6571fc926ad37cc7396fc5808a5. No branch, worktree or fresh project copy was created.
- New private checkpoint AD010/hulk-cloud/research/2026-12-31/usa_owner_registry_pe_reaudit_382/ records the CP87–92 owner-registry impact and adds a strict PE-section/PData re-audit tool plus synthetic tests.
- CP87 registry_diff.py, CP88 diff.py and CP89 diff.py directly fetch PPC instruction words using struct.unpack_from(">I", image, pc - BASE)[0] from the same decrypted USA PE file image SHA aeb9ff9e... . That is invalid for .text, whose PointerToRawData differs from RVA by 0xBA00. The old CP87–89 PPC differential results, direct branch/caller claims, ABI conclusions and observer/lifecycle semantics are therefore quarantined pending a fresh section-correct disassembly.
- CP90 storage/teardown, CP91 guarded registration and CP92 pool stress tests remain useful as tests of the C++ host models. Their prior comparison to the USA PPC oracle is not accepted until CP87–89 instruction reads are rebuilt from corrected PE bytes. CP92 explicitly performed no new PPC differential; its VM pool semantic labels also remain provisional until their own source windows are independently revalidated.
- The existing owner-registry C++ headers and tests are preserved. They are not silently deleted, and their host-side regression outcomes are not represented as retail-USA source equivalence.
- CP382 candidate inventory includes owner-table/tree leads 0x826B1838, 0x826B1848, 0x826B18D0, 0x826B1938, 0x826B0918, 0x826B0BE0, 0x826B0C60, 0x826B1050; association/observer leads 0x826C92D8, 0x826C9578, 0x826C93F8, 0x826C95E8, 0x826C99C8, 0x826C9688, 0x826C9458, 0x826C9790, 0x826C9830, 0x826C9938; slot references 0x826B3960/0x826B39B8; and VM pool/slab leads in 0x826B.../0x826E... . It maps each lead through the real PE section, finds its authenticated PData owner, hashes that code interval and scans direct I/B-form branches with PData target joins. This is a candidate census only; no USA owner-registry ABI or semantic match is claimed yet.
- CP381 private import/indexed-UP re-audit tools also exist under research/2026-12-31/usa_pe_import_up_reaudit_381/, including the signed-low lis + addi correction. They have synthetic tests but the full USA input audit has not yet been run and results have not yet been promoted to public CI.
- Latest fully completed Windows QA candidate remains run 52960731483 / source 8e60180c96361c5e8533facad6e12168a11b27dc; exact private ZIP SHA and its limitations are recorded below. The later PE/PData workflow 52974155883 and the follow-up run 52975765982 were cancelled before producing a new EXE; neither is a completed build. The newer Windows run 52976596097 is currently in progress on source 9748c91c089db6571fc926ad37cc7396fc5808a5 and must be observed before updating the successful-candidate baseline.
- No project completion percentage is recorded. The transition candidate still is XEXRecomp + EoR Vulkan, not zero-Xbox and not gameplay-certified.

---

## Current verified continuation — 2026-12-31 (CP377/378 PE remap corrected; Havok re-audit now PData-aware)

- Canonical NativePC source remains the single public main branch. Current source head at this continuation update: 42f35f2278d304f4f9f75a83e57b94d0dcbe081d. No branch, worktree or parallel project line was created. pc2008_mod/ remains separate.
- Latest fully completed Windows QA candidate is build run #1627 / Actions run 52960731483, source commit 8e60180c96361c5e8533facad6e12168a11b27dc, conclusion SUCCESS. It passed USA XEX authentication, GAMMA metadata/crosswalk checks, PE section-offset audit, PData/EndVertices/UP static checks, all six required private EoR banks, 24 original PC UI textures, native archive/AOT/texture/scene/stream tests, compilation, package manifest verification, strict import audit, private ZIP upload, re-download and SHA parity.
- Exact verified candidate asset in private AD010/hulk-cloud release hulk-ci-input-on-publish: Hulk-XEXRecomp-USA-QA-8e60180c9636-52960731483.zip; 91,565,095 bytes; SHA-256 de1ca9097dd0952634025d103ed2bca8ba33394411d13a375c1e441fba6f0cb1. This is a real Win64 executable package, but the workflow explicitly labels it XEXRecomp + EoR Vulkan, NOT zero-Xbox and NOT gameplay-certified. The host-only job was skipped; no campaign launch or live Vulkan gameplay frame was tested.
- The completed run's GAMMA report was metadata-only for instruction crosswalk: Project GAMMA source XEX SHA 0d99a3df3d4947d2af0c85971e9ffe894fc4aa96d115c41c8b3226f139a8d5ad differs from pinned USA SHA 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0. Do not infer byte-level instruction identity from numeric PPC address overlap.
- CP377 remains the controlling USA PE layout correction. The exact decrypted USA PE file image is SHA aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29, 21,594,112 bytes, ImageBase 0x82000000, SizeOfImage 0x0140E200. .text has RVA 0x1B2000, VirtualSize 0xBAF523, PointerToRawData 0x1A6600, SizeOfRawData 0xBAF600; therefore direct file_image[VA - ImageBase] reads .text from the wrong file offset by 0xBA00. Other sections have distinct offsets: never apply one global delta.
- Public ci/hulk_pe_file_image.py now supplies strict PE32 parsing, section-backed VA reads, zero-fill/overlap rejection and reconstruction of a real loaded image. Public GAMMA instruction reads reconstruct loaded memory from PointerToRawData before using VA - ImageBase; report fields distinguish PE-file SHA from loaded-image SHA.
- Public ci/audit_usa_havok_worker_dispatch.py no longer blesses the old CP335 15-slot/14-task table, subtype-2 meaning, old task-body hashes or old worker ABI. Those findings remain explicitly RETRACTED_BY_CP377_CP378. Corrected code-range hashes/BL edges are emitted as candidates only.
- A further update now decodes the authenticated file-backed .pdata section independently: it verifies 31,053 non-overlapping intervals for the pinned USA PE; annotates each candidate code window with its PData owner at start/end and exact-range match; and annotates direct BL edges with their source/target PData owners. CI requires those fields and uploads the sanitized JSON audit report only to private hulk-cloud, then re-downloads it and verifies SHA-256. The newest workflow run for this code is #1640 / 52974155883, source 42f35f2278d304f4f9f75a83e57b94d0dcbe081d; it was in progress when this index was updated. Do not call the PData-aware re-audit passed until that run completes.
- CP378 source-consumer review extends the address-reader quarantine beyond CP363–CP376: CP295/299 .text/.xidata RVA-as-file-offset import reads; CP334–340; CP348–356; CP360–362; CP366–367; CP372–373. Keep these old reports as provenance only. Do not transfer their function hashes, PPC instruction assertions, direct BL edges, task semantics, register/stack ABI or caller-graph conclusions into native C++ until re-derived against corrected bytes. .pdata boundary metadata and .rdata RTTI/vftable bytes remain independently retainable only where section geometry proves the source bytes align; they do not prove code semantics.
- Known graphics source boundary remains: XDK kind 0/1/3 mappings have independent evidence; kind 2 DrawVerticesUP still lacks a verified USA entry/caller route and must remain fail-closed. Do not alias it to EndVertices or the disputed DE90 helper. 0x8288DE90 has one outgoing BL to an interior instruction at 0x82891E28, no direct BL callers; 0x8288D950..0x8288DE80 has no direct BL callers.
- Native asset status must be read by runtime layer, not by converter count alone. The original USA model/texture/TexStream readers and HPK exporters exist; the native HPK resource runtime can load normalized models/textures and the original-ARC session can stream USA resources on Vulkan. However, neither is yet a complete source-owned scene/Draw producer. The current transitional QA EXE still uses the USA PPC guest and guest Draw/Present hooks; the independent native HPK runtime has no complete game world placement, material binding, animation/gameplay update or final frame lifecycle.
- Native Havok work remains bounded: heap/provider/thread-local cache/scheduler/FinishJob pieces and tests exist, but retracted CP334–373 PPC-derived task/function claims must be revalidated first. Full OS worker-pool integration, all task bodies/callees, hkpWorld lifecycle, collision/constraint/contact/island pipeline and solver/gameplay acceptance remain open.
- Product acceptance is not achieved: no verified standalone native game loop/WinMain independent of XEXRecomp, no source-owned native world-to-Draw-to-Vulkan Present path, no complete converted asset closure replacing required Xbox IND/ARC runtime data, no campaign launch, no complete input/UI/audio/save path, and no final zero-Xbox PE/import/dependency audit.
- Do not report a completion percentage. Treat the 8e60180 ZIP as the latest successful transitional QA baseline only; treat 52974155883 as the current PData-aware revalidation build until its final result is observed.


## Current NativePC continuation — 2026-12-30 (USA PPC call edges pinned; CP283 allocator corrected)

- Source tip before this continuity refresh: `f2372e6714a47680073fcea9985cf6216b591212`. Public changes remain on the canonical `main` only; no branches or worktrees were created. `pc2008_mod/` remains a separate PC2008 x86/D3D9 track.
- The USA audit `ci/audit_usa_segment_manager_targets.py` now pins the true direct BL and three exact non-call instruction words for the disputed UP/buffer helper. The private mapped-USA run verified the 31,053 embedded PData records against the CSV. Synthetic tests cover both positive BL and negative non-BL instruction guards; the Windows gate requires one BL result plus three verified non-BL results.
- Exact USA identities: mapped PE SHA-256 `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`; PData CSV SHA-256 `155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a`. Embedded PE `.pdata` produced 31,053 function records; all 31,053 matched CSV. The mapped PE `.text` and separately extracted PPC ELF text (12,252,451 bytes) were byte-identical. Proprietary data remains private.
- The only direct BL in `0x8288DE90..0x8288DF30` is `0x8288DE90`, word `0x48003F99`, to interior instruction `0x82891E28` in PData owner `0x82891C38..0x82891ED4`. DED4 (`0x38FE0014`), DEF0 (`0x390B0200`) and DF1C (`0x3B000013`) are respectively `addi r7,r30,0x14`, `addi r8,r11,0x200` and `li r24,0x13`; none is a branch. DE90 has no direct BL callers.
- The distinct helper `0x8288D950..0x8288DE80` has no direct BL callers. Its internal BLs include calls at `0x8288D990` and `0x8288DE04` to the same interior instruction `0x82891E28`, plus other helpers. The indirect route and public DrawVerticesUP ABI remain unresolved; keep UP geometry fail-closed and `source_r11` as provenance only.
- XDK `Kind` coverage remains: `0=DrawVertices` at `0x8288DF30`; `1=DrawIndexedVertices` at `0x8288E318`; `3=EndVertices` at `0x8288D8F8`; kind `2=DrawVerticesUP` is unmapped to a verified USA XDK entry/caller. Seven direct BL caller/owner pairs for kinds 0/1/3 have been verified. Do not alias UP to EndVertices or DE90; keep UP replay fail-closed and `source_r11` as provenance only.
- The CP283 segment-manager address labels are not valid function-entry contracts. `0x824D57A0` is a no-link branch to `0x824D76C8`; this target is a generic open-address hash-table insertion routine with **61 direct BL callers from 43 PData owner functions**, and calls a resize helper `0x824D7AA8`. `0x824D5798` is BLR; `0x824D6160/6168` are interior instructions in `0x824D6140..0x824D61A0`. The CP283–CP325 notes may preserve historical bounded execution outputs, but their labels/ABI cannot be used to design the native segment allocator.
- The local CP283 tarball copy does not match the expected archive SHA and fails XZ integrity; it is incomplete and has not been used as source evidence. Do not call the source private Git blob corrupt; only the local recovered copy failed verification.
- Havok CPU worker selector 0/1 remains verified separately through `0x82530C78 -> 0x82530990 -> 0x8253DD20`, stored at prepared-context `+0x08). Native builder rejects >=2; tests cover valid 0/1, invalid 2 without mutation, and dispatcher forwarding. `ci/build_hulk_nativepc_direct.ps1` includes the worker-context test. No hosted job has yet compiled or executed the latest selector changes.
- The USA worker-loop evidence is now independently pinned in `ci/audit_usa_havok_worker_dispatch.py`: function `0x82530990..0x82530C30`, the 15-entry table at `0x82530A4C`, 14 direct task-body targets and full body hashes, subtype 2's no-executor return-to-queue path, and common queue completion helper `0x828E77E0..0x828E7B80`. Six synthetic tests and a manual Windows real-image audit are wired into `.github/workflows/hulk-free-windows.yml`. The mapped USA image passed the audit locally; there is no hosted result for this HEAD.
- This does not close the worker runtime: task handlers/callees remain incomplete (only bounded accumulator and solver-export pieces exist), no native OS worker pool/entrypoint is integrated, and no hkpWorld/solver/gameplay lifecycle exists. JobPop selector callbacks and FinishJob tags are distinct tables; do not conflate either with the CPU worker subtype table.
- Source-only Linux verification remains run #98 / `52616276511` at source/test SHA `9349f63306a9881b9710a31f6461b2b592e3b38c` (GCC 72/72, Clang 72/72, Python contracts, ASan/UBSan 4/4). This predates the current audit and worker-selector edits and is not evidence current HEAD builds.
- The latest hosted Windows host-only pass remains #1402 / `52398599053`, source `48409e741ebf9f8190cd9b48ef7d999012549276`. Current manual workflow remains transitional `native_recomp_candidate`; it is not a zero-Xbox game build. The PC2008 workflow is separate.
- Product remains unfinished: no standalone `incredible_hulk.exe`/WinMain/game loop, independent native world-to-Draw producer, authentic Vulkan gameplay Present, complete Havok world/solver/worker integration, end-to-end UI/input/audio/save, final zero-Xbox PE/dependency audit or gameplay acceptance.

## Previous NativePC checkpoint — 2026-12-28

- Canonical writable branch remains `main`. Current NativePC source tip: `fca60395644711c00c5cb9109ae09e24a4a18323`; original IND/ARC integration checkpoint: `4569cf80038a709a27babd440ef9e9626e95e09c`. No task branch or worktree was created.
- History consolidation commit `023e409f4279628404cb3445826dcab9141718ed` has the previous `main` plus every one of the 33 non-main branch tips that existed in the repository at consolidation time as parents. All those branch histories, including unique research commits, are reachable from `main`; no branch history was discarded. The previous `nativepc/zero-xbox-pc-gpu-cutover` ref is not present in the current branch list.
- The December 25 `nativepc-preserve-original-ind-arc` implementation is now ported into the current `main` tree: the production EoR/Vulkan CMake target includes the native original archive reader and texture residency; the live resource bridge uses authenticated `INDEX.IND`, `MODELS.ARC`, `TEXTURES.ARC` and `TEXSTREAMS.ARC`; startup verifies a coherent pinned-USA family and its indexed coverage. The runtime checks the expected 4,174 Models, 6,669 Textures and 5,836 TexStreams entries.
- The current zero-guest CMake graph also compiles `hulk_eor_native_pc_archive_runtime`, which owns the original archive model source, async `NativeWorldStream`, Diligent mesh uploader and original archive texture residency. It does not yet produce world placement, material bindings or Draw commands. Its residency handles authenticated standalone inline cube textures separately from the mip-backed image classes. The runtime owns the immediate Vulkan context and uses context-level flush/wait for safe teardown. The runtime exposes only source-hash-validated request/lookup/retry operations, strong resident-model references and texture acquisition; raw stream/uploader references remain private. Uploaded models preserve each source surface's exact indexed texture-candidate list without inventing shader/sampler assignments. The HPK cache, archive runtime and legacy renderer share one CMake mesh-buffer backend target, compiling its implementation once. The HPK cache and original ARC runtime share one CMake mesh-buffer backend target. RetryFailed rechecks membership in the same immutable USA Models hash set before touching the worker queue.
- The native FinishJob completion callback now covers all 13 USA switch tags (CP357–CP359). The counter-first handlers for tags 1/2/4/7/8/9 validate only the four-byte counter on partial work and require their larger mapped state span only at terminal transitions.
- The runtime, cube-admission, immediate-context shutdown, model API encapsulation, surface-candidate retention and range-policy regressions are committed. No hosted Windows run or gameplay acceptance has been recorded after these latest edits.

- `models.hpk` and `textures.hpk` remain available as optional offline conversion/cache formats; they are no longer required by the active original-archive resource bridge or by the runtime package verifier. Original game archives remain user-supplied and are not embedded in the release package.
- This is a source integration, not proof of a complete zero-Xbox game. The active EoR bridge still consumes XDK-captured Draw provenance; no independent native game lifecycle, complete gameplay simulation, source-owned scene/Draw producer, standalone `incredible_hulk.exe`, authentic gameplay frame or gameplay acceptance is established here.
- No Windows build, source preflight or game launch was run after these integration commits. The last reported Actions runs are earlier revisions and are not evidence for this HEAD. Do not claim compile or gameplay success until a new controlled validation completes.
- GitHub currently lists 34 refs: `main` plus 33 historical refs. There are no open pull requests. All historical branch tips are already reachable from `main`, so their refs can be deleted without losing commit history. The connected GitHub interface exposes ref reads/updates but no ref-delete operation; physical deletion remains outstanding and must be done from GitHub's Branches page. Do not install local Git for this.
- The Windows Release workflow remains manual-dispatch-only. Do not add a cleanup workflow, re-enable push-triggered build loops, or create duplicate workflows.
- Its only manual targets are `native_host` (zero-Xbox host/resource/CPU validation; no game EXE/ZIP) and `pc2008_asi` (the separate x86/D3D9 bridge). The broken transitional `xbox_nativepc` PPC/ReXGlue target is removed.
- `pc2008_mod/` and the private PC2008 bridge remain untouched.

## Retired duplicate root-level XEXRecomp tree — 2026-12-28

- Removed the redundant root-level `xexrecomp_port/` directory after a full 70-file path/SHA comparison against the existing `native_port/recompiler/` source tree.
- Preserved `native_port/recompiler/` byte-for-byte. It contains the fuller legacy research/source patch chain and its explicit zero-Xbox release gate; it must not be enabled, linked or packaged as the final NativePC product.
- No new branch, worktree, parallel repository, alternate release path or duplicate top-level development folder is created. Continue NativePC product work inside `native_port/`; keep the original x86 PC2008 bridge in `pc2008_mod/`.
- Removing the duplicate research copy does not produce an EXE. The actual native application lifecycle and independent game Draw/Present producer remain open product blockers.


## Native FinishJobFunc completion dispatcher — CP357–CP359 (2026-12-27)

- Public `main` revision validated by hosted Windows run #1311: `2d63b4359e01298c1518fbfa61fe1f8fcc9f5cc1`; run `52071034733` SUCCESS, 4/4 HPK/DDS regressions and 11/11 native CTests.
- `NativeHavokFinishDispatcher` now implements all 13 USA FinishJobFunc switch tags 1–13. This is specifically the completion callback state machine, not the surrounding worker/task/world implementation.
- CP357 validates tags 6 and 11; CP358 executes the tag-4 branch, including the optional inline tag-5 ring-0 publication and primary tag6/tag7 record; CP359 replays tags 8, 9 and 10. Mapped USA image SHA remains `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`; function and switch-table hashes are recorded in BUILD_STATUS.md and the private replay notes.
- C++ tests verify tag4 dual-output ordering, tag8 continuation/range terminal paths, tag9 normal/alternate branches, tag10 linked-node writes, tag11 block arithmetic/boundaries and queue1 tag12 consumption. Unsupported tag14 remains fail-closed.
- Private CP358/CP359 notes and exact replay JSON are at `AD010/hulk-cloud/main`:
  - `research/2026-12-27/usa_havok_finish_job_tag4_358/`
  - `research/2026-12-27/usa_havok_finish_job_tags8_9_10_359/`
  - private evidence commit: `971605029c2eb78956ebd0d6cc713ceed297eae2`.
- Important boundary: CP359 handles the Xenon `ld/std` 8-byte transfers with exact-address memory-transfer hooks because Unicorn PPC32 does not implement those instructions; surrounding control-flow instructions execute. No full PPC64 epilogue, native JobPop task bodies, complete worker pool, hkpWorld/solver or game runtime is claimed.
- The JobPop callback table (CP334) and CPU worker subtype table (CP335) are separate. The native JobPop adapter has bounded translations for selectors 0, 1, 4, 7, 8, 9, 10, 11, 12 and 13; selectors 2, 3, 5 and 6 remain fail-closed. The CPU worker table has 14 direct task-body targets plus subtype 2's no-executor path, but the 14 complete task bodies/callees and worker-pool owner are not ported. Continue from CP335/CP340 identities without re-extracting the USA image. Product-level blocker remains the standalone native game lifecycle and world→Draw→Vulkan Present producer.

## Duplicate integration folder retired — 2026-12-28

The former root-level XEXRecomp copy has been removed. Its complete-file comparison, preserved `native_port/recompiler/` research boundary and product blockers are recorded in the current checkpoint at the top of this index. Do not recreate the duplicate directory or treat the historical research harness as a zero-Xbox game build.

# Hulk project continuity index

## Native Havok worker owner swap and source reference semantics — 2026-12-24

- Public source milestone: commit `0b91e91a3cafccb4682f7f921ae6e020f500942d` adds
  `NativeHavokWorkerJobMemoryScope` for the verified USA worker callback
  `0x829770B8`: cache limit 16, row-3 32-byte sidecar token allocated immediately
  after TLS publication, then class-1 worker stack from worker+0x14C,
  class-26 scratch buffer and source teardown order.
- The scope is a native x64 ownership adapter, not a PPC layout replica, OS
  scheduler or complete Havok job dispatcher. Exact-capacity requests reuse
  the class-26 buffer; any distinct nonzero size replaces it; size zero frees
  the buffer and returns the sidecar token to row 3. The sidecar consumer
  routines remain unresolved.
- Private CP327 reconstructs the callback; CP328 executes the USA
  `0x824DAE48` refcounted TLS swap; CP329 executes the USA
  `0x824DB820` destructor and `0x824DB1C8` cache drain. The constructor
  `0x824DAEB0` initializes the owner refcount at `+0x14` to one.
- The native swap must increment the incoming reference, decrement the prior
  owner, finalize it only at zero, and leave the thread-context slot at null
  after the worker clears its owner. It must not silently restore the prior
  owner; an outer owner explicitly republishes itself when its scope resumes.
- The thread-owner destructor must return still-owned raw allocations
  through `DeallocateChunk(original_request_size, memory_class)`, not call
  the lower backend with that request size. A 337-byte aligned raw request
  maps to the thread-memory 512-byte row (the row table ends at 512). A cache
  miss refills four blocks; all four cross the backend's >=512 large-allocation
  boundary, with one returned and three retained. The regression checks zero
  live small / four live large before destruction and zero in both categories
  after the owner flushes its cached rows and outstanding aligned block.
- CP329 confirms cache rows drain 16 down to 1, with provider batches capped
  at four. Existing native `ReleaseCachedMemory` uses that order and batch cap.
- Private CP330 executed the USA sidecar/cache paths. In particular,
  `0x824DB2E8` handles a full 16-entry row-3 cache by releasing eight existing
  entries in two provider batches of four, then inserting the new 32-byte
  token, leaving nine. The former native `DeallocateChunk` limited the entire
  flush request to four and left thirteen; this patch asks `FlushRow` to flush
  all entries down to half capacity while preserving its four-entry provider
  batch limit. The updated regression asserts two batches, eight released
  blocks, nine cached entries and nine live backend blocks after the insert.
- CP331 executed external stack registration `0x828F0458`: replacing an owned
  stack first releases its owned scratch/sidecar path, then records caller-owned
  base/current/end/guard and clears ownership without allocating the external
  region. The actual descriptor/ TLS-sidecar caller relationship is unresolved,
  so this setter is not wired into production code.
- CP332 confirms the worker allocation order and size policy. The public
  `NativeHavokWorkerJobMemoryScope::Start` allocation order now matches USA:
  TLS owner + row-3 token before class-1 stack allocation/registration, then
  optional class-26 scratch. Its `EnsureScratchCapacity` supports replacement
  on any distinct nonzero size, including shrink, and exact-size reuse.
- Windows source-validation step 8 passed for commit
  `0b91e91a3cafccb4682f7f921ae6e020f500942d`; run #1042 is still executing
  the full XEXRecomp + existing EoR Vulkan candidate. That run is not a
  standalone Win64 game build or gameplay result.
- The public follow-up commit `212ce010525fe075e523f13127864edb53258010`
  implements the source-confirmed `0x828F03A0` transitions: exact-size reuse,
  replacement on any distinct nonzero size (including shrink), and size-zero
  release of both the class-26 buffer and row-3 token. The regression checks
  release/reacquire and allocation headers.
- A root-context integration defect was then identified: an existing
  `NativeHavokMemoryContext` rejected reinstallation after a worker had
  replaced and cleared the TLS owner. Its root install now republishes the
  retained owner through the same refcounted source setter; root uninstall
  delegates cache-drain/TLS release to that owner once. The new regression
  exercises root → worker → null → explicit root rebind → root teardown using
  the actual 26 MiB native root provider.
- Windows source-validation for these commits is not yet confirmed; the
  queued workflow must compile and run the focused worker/root regression.
- Runs #1049–#1051 reached the worker-memory test but failed because
  its allocation-count expectation was incomplete. The 337-byte raw request
  selects the 512-byte row; the cache miss refills four blocks. Each 512-byte
  block is a backend large allocation, so the correct pre-destruction count
  is zero live small / four live large (one returned, three cached), followed
  by zero in both categories after final cache drain.
- Run #1047 then reached the same standalone source test and exposed a
  regression typo: live-allocation fields were read from
  `NativeHavokThreadMemory::Statistics` instead of
  `NativeHavokBackend::Statistics`. The test now queries the backend
  statistics from the correct owner. Its later row-boundary expectation is
  recorded in the run #1049/#1050 note above.
- Run #1046 failed before CMake while linking the standalone
  `eor_native_havok_thread_memory_test.exe`: the updated test constructs
  `NativeHavokMemoryContext`, whose object graph requires the out-of-line
  context, packfile-image and packfile translation units. The manual
  `clang++` source list omitted those three units and returned linker exit
  1120. Added `eor_havok_native_memory_context.cpp`,
  `eor_havok_native_packfile_image.cpp` and `eor_havok_packfile.cpp` to
  that test link command. The same units already belong to
  `hulk_native_core`; the CMake target was not changed.
- No claim is made that the native Havok world, solver, 15 USA physics-task
  handlers, OS worker pool or live gameplay are complete.


## Supplied NativePC startup log and import gaps — 2026-12-21

The owner-supplied `hulk.log` records successful early startup: standalone EoR Vulkan host initialization, USA guest boot from the embedded image, USA INDEX/ARC reads and three guest threads. It reports 38 unresolved XAM/Xbox kernel function imports and ends before the first original EoR frame or process exit/exception. It does not prove that a particular missing import caused termination. See [native_port/analysis/BUILD_LOG_2026-12-21.md](native_port/analysis/BUILD_LOG_2026-12-21.md).

Reuse the private authenticated research in `AD010/hulk-cloud`: CP271 `research/2026-12-18/usa_xex_import_inventory_271/`, CP272 `research/2026-12-18/host_import_coverage_gaps_272/STATIC_REVIEW.md`, CP273 `research/2026-12-18/missing_import_caller_abi_273/STATIC_REVIEW.md`, and CP282 `research/2026-12-19/usa_kernel_missing_imports_282/STATIC_REVIEW.md`. CP271 records 1,502 direct relative PPC `BL` callsites and explicitly excludes indirect `bctrl`, function pointers, tail branches and data-driven dispatch. Eight currently missing XAM ordinals have 11 direct-BL callsites. Do not re-extract the XEX or add no-op HLE exports.



## Direct XEXRecomp runtime audit — 2026-12-21

A source-level audit of public `main` `098dafe46c13d02601ebd3e2de6ff0bfa0b050e5` is recorded in [DIRECT_RUNTIME_AUDIT_2026-12-21.md](native_port/analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md). It distinguishes the active direct XEXRecomp path from the legacy NativeX/NativePort path and records confirmed gaps: target-content history is implemented and unit-tested but not wired to live owner lifecycles; the native FMOD service is linked but not activated by the direct host; Havok world/solver/TLS are not installed as the physics runtime; PC Settings tick helpers have no active direct call site; mouse camera remains guest right-stick emulation. The direct input bridge, PC prompt switch, and physical Vulkan Present implementation are connected in source. The newly supplied manual-run log confirms early guest startup and archive reads, but no first EoR frame or gameplay acceptance.

Build #970 `50777161373` was compared with the current HEAD: subsequent public commits are documentation-only, so the direct C++/CMake source is unchanged from the tested build revision. The workflow compiled and packaged the executable but did not spawn `incredible_hulk.exe`; it is not a launch or gameplay pass.


## Native Havok root-memory ownership — 2026-12-21

The fixed provider can own aligned root storage retained by the shared heap.
The heap reopens only regions it previously released, using the recovered
prefix operation. Rechecking the USA PPC instructions corrected whole-region
acquisition to require the lower cursor to equal the base. Upper-bound queries
and updates at slots +0x1c and +0x20 follow those instructions. The borrowed-span
constructor remains available.
The fixed-provider regression covers destruction, reuse, reset and cursor
boundaries. `ci/diff_hulk_havok_provider_cursor.py` compared 10,030 cases
against the SHA-verified USA PPC image using the native probe. Released host
regions report zero available bytes. No image bytes are included in the test.
The native world, solver and root-thread TLS integration remain
unverified and are not installed as the game's physics runtime.

**Last verified:** 2026-12-21 (UTC)  
**Purpose:** durable resume pointer for ChatGPT chats, coding agents, and human contributors. This file is an index, not a replacement for the source repositories or private evidence archives.

## Non-negotiable resume rule

Continue from the newest verified state. A new chat, context limit, model change, subscription change, or missing local workspace is **not** a reason to restart a completed operation.

**Single-branch rule for all sessions:** `main` is the only writable branch in `AD010/Hulk-NativePC-Source`, including the PC2008 Bridge and decompilation workstreams. All ChatGPT chats and coding agents must edit and commit directly to the latest `main`; never create/use feature, work, fix, experiment or chat-specific branches, worktrees, forks or routine PRs. Read `BRANCH_POLICY.md` and run `python ci/require_main_branch.py` before source/build work. Re-fetch `main` before each commit, require the expected HEAD to match and re-apply after concurrent commits. Never force-push, reset or overwrite. Existing non-main refs are read-only historical references until safely removed.

Before saying that prior files or context are unavailable:

1. Search the ChatGPT Library for the latest Hulk NativePC, PC2008, Bridge, and decompilation handoffs.
2. Inspect the current GitHub repositories, branches, HEAD commits, recent diffs, and Actions results using the available GitHub connection.
3. Read the workstream-specific resume document linked below and follow its private checkpoint pointer.
4. Restore only missing authenticated files from the newest compatible private checkpoint, verifying SHA-256. Never re-extract or regenerate data merely because the current chat workspace is empty.
5. If one source genuinely cannot be accessed, identify the exact inaccessible repository/file/permission boundary. Continue all independent work that is available; do not claim that all context is missing.

Do not ask the owner to re-upload files already present in Library, a connected private repository, or an authorized runner. Do not assume a prior conversation's temporary `/mnt/data` path still exists; use the Library/repository locators and verify before materializing.

## Workstream boundaries

These are distinct projects and must never be merged into one architecture:

1. **NativePC recomp:** Xbox 360 USA game logic migrated to Windows x64, with the existing native EoR Vulkan renderer. Public source repository: [`AD010/Hulk-NativePC-Source`](https://github.com/AD010/Hulk-NativePC-Source), branch `main`. Private inputs and build artifacts: [`AD010/hulk-cloud`](https://github.com/AD010/hulk-cloud).
2. **Original PC2008 Bridge:** modification of the original Windows x86/D3D9 game. Source lives under `pc2008_mod/` in the same public source repository. Private research/resources live in `AD010/hulk-cloud` and the ChatGPT Library. This is not the XEX recomp.
3. **XEX/PC decompilation and matching:** authenticated reverse-engineering evidence, instruction-level reproducers, matching ledgers, and private mapped images. This supports the other projects but is not a separate game build and must not be repeated from extraction.
4. **Retail Bridge Advance-series checkpoint:** `Hulk_Retail_Bridge_SHARED_HANDOFF_499.md` is an additional private research checkpoint. Do not confuse its Advance-series experimental banks with the installable PC2008 ASI or with NativePC. It is explicitly not an installable/gameplay-validated package.

## Verified repository state — 2026-12-12

### Public source repository

- Repository: `AD010/Hulk-NativePC-Source`
- Default branch: `main`
- `main` HEAD used as the base for this source-gate checkpoint: `f041074a444e6572bf8b9dc8036c01d9f2afbed3` (2026-12-13); this continuity update is its direct child.
- Latest verified Windows NativePC build/package revision: `bc53210a4f446d10980914fa258cfcf729cb0623`. This is an ancestor of current `main`, not its HEAD.
- There are 15 commits after the tested revision. They include the USA city-distance/LOD x5 adjustments (`e806d484`, `a3ae639c`), NativeX/diagnostic and legacy ImGui source moves (`7ba4f340`, `51365b92`, `40f4604f`), main-only collaboration policy enforcement (`2b09d3d3`, `b301a1f1`, `457e1fb0`), gamma target-format propagation into live PSO/attachment selection (`329f59ce`, `85c4118d`), TOML regression corrections (`cc854d57`, `3f796540`), and continuity/test-path updates (`162b70f1`, `101dcba0`, `68dea315`), and source-gate runner/test repair (`f041074a`). The structural CMake/PowerShell/source-move and live-format mapping changes were **not** included in successful #468 and have no returned Actions run for current `main`. Treat current `main` as not yet Windows-build-verified after these changes.
- Always fetch the actual current `main` HEAD before work and before every write; use the expected-HEAD ref lease.
- Root instructions already present: `AGENTS.md`, `CLAUDE.md`.
- Relevant durable source pointers already present:
  - `native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md`
  - `native_port/analysis/DECOMP_RESUME.md`
  - `pc2008_mod/docs/PC2008_RESUME.md`
  - `pc2008_mod/bridge/IMPLEMENTATION.md`

### Latest observed NativePC Actions result

- Run: [49029094073 — run #468](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/49029094073)
- Head SHA: `bc53210a4f446d10980914fa258cfcf729cb0623`
- Result: **success**.
- The `Hulk NativePC - existing EoR Vulkan application` job completed successfully: Windows toolchain validation, source/build-entrypoint checks, private USA EoR/PC UI bank authentication, pinned USA XEX authentication, EoR Vulkan Windows application compilation, source-free runtime ZIP verification, versioned private game ZIP assembly and delivery all passed.
- The separate `Original PC 2008 - Win32 ASI Release candidate` and `Hulk XEXRecomp - isolated runtime research build` jobs were **skipped**.
- Private release asset: `Hulk-NativePC-Vulkan-PresentFix-bc53210a4f44.zip`; size `52,183,509` bytes; SHA-256 `fdb5cdefd041af91045afd986e42c2297980c1e61d25bd5dcc163054df219291`; private release tag `hulk-ci-input-on-publish`, asset ID `871929536`.
- This proves compilation and private ZIP assembly for the exact tested SHA only. It does **not** prove correct gamma pixels, a complete in-game EoR frame, playthrough, HDR correctness or final independent retail runtime.

### 2026-12-12 — Xenos gamma target implementation checkpoint

- Xenos color format 1 is represented by a distinct logical `GammaRgba16Unorm` state and linear physical `RGBA16_UNORM` working attachment. Format 0 remains `RGBA8_UNORM`; format 7 remains true `RGBA16_FLOAT`.
- The gamma path carried into tested revision `bc53210a4f446d10980914fa258cfcf729cb0623` includes source format propagation and PSO attachment mapping, shader-cache key/RECTLIST fixes, linear fragment outputs for fixed-function blending, gamma-aware full/rectangular `ClearF`, intermediate Resolve conversion back to gamma-encoded RGBA8 (including region offsets and an MSAA per-sample path), and a PWL RGB/alpha-preserving output conversion shader.
- The Windows #468 job compiled and packaged that revision. Its gamma test compiled and ran as part of the Windows source/build-entrypoint step. This is not a GPU readback or proof that the generated gamma conversion SPIR-V executes correctly in a real Hulk frame.
- Remaining validation: run the exact current `main` checkout through the existing approved Windows build gate after the post-`bc53210` source-layout/CMake changes are reviewed; verify `RGBA16_UNORM` sampled/color-attachment/blending and MSAA support on the actual Vulkan adapter; exercise clear, blend, partial Resolve, final Present and alpha in a captured game scene. No new workflow or release run is authorized by this checkpoint.
- Preserve the existing gamma changes; do not replace them with shader-side gamma encoding before blending or repeat the original XEX/resource extraction.

### NativePC architecture status — read current source, do not infer completion

The current public README states that `native_port/` contains the production EoR Vulkan renderer and that the EoR host is the selected sole presentation owner in the Windows game target. It also explicitly records remaining transitional ReXGlue/XDK guest-runtime integration and staging of `rexruntime.dll` plus `rexgpu-xenos.dll` in the existing build. `xexrecomp_port/` is a separate research candidate and is not yet connected to the EoR GPU/Present path. The independent final target remains direct XEXRecomp game/runtime execution feeding the existing EoR Vulkan renderer, without Xenia/PM4/EDRAM runtime rendering.

Therefore:

- Preserve the existing EoR renderer; do not replace it with NativeX, an emulator renderer, a new backend, or a simplified demo renderer.
- Do not describe the project as a completed independent retail port solely because the Windows build or ZIP succeeded.
- The next implementation priority remains the first complete, authenticated in-game EoR frame through the real Draw/material/shader/texture/depth/Resolve/Present path, followed by visual correctness and the remaining runtime systems.
- Keep the existing one manual Release workflow and current validation gates. Do not create another workflow or launch expensive release/package jobs without the owner's authorization.

## NativePC continuation sources

1. Fetch current `main` first. Never reset it to a historical handoff commit.
2. Read `native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md` for architectural decisions and acceptance criteria, but treat it as a dated reference rather than proof of current status.
3. Read `native_port/analysis/DECOMP_RESUME.md`; its public header is older than the current private checkpoint. Follow the private pointer in the next section.
4. Preserve original user assets, XEX, XEXP, ARC/IND, private shader banks, generated proprietary outputs, and game-bearing captures in private storage only.

## Decompilation continuation — current private pointer

- Public pointer: `native_port/analysis/DECOMP_RESUME.md`.
- Private canonical resume: [`AD010/hulk-cloud/main/research/2026-12-04/pc_usa_vm/DECOMP_RESUME.md`](https://github.com/AD010/hulk-cloud/blob/main/research/2026-12-04/pc_usa_vm/DECOMP_RESUME.md).
- Private repository `main` latest observed HEAD: `7929a6dfe6164fa14a4be7fe82542c34f0c090a4` (2026-12-12), which corrected the mapped-image hash in the checkpoint 244 record.
- Latest checkpoint referenced by that private resume: checkpoint 244; ZIP SHA-256 `5a2926bd67e0ca35da41fa1df36b6433ae4d9ef9922b575bb6489bf63988fca8`.
- Reuse the authenticated mapped USA image from checkpoint 241 and the existing source/test/reproducer history. Do not decompress/extract the XEX again.
- The private resume's latest recorded update is Update 22: USA kernel virtual-memory imports and original region acquisition, with bounded PPC interpreter comparisons for `824C74C8` and explicit modeled kernel API boundaries. It is not a live Xbox kernel or full-game validation.
- The 2015/2399 exact-body matching ledger is a scoped historical count from checkpoint 03, not global decompilation coverage and not a current overall percentage. Keep exact machine matching, semantic reconstruction, and runtime integration separate.

## Original PC2008 Bridge continuation — current private pointer

- Public pointer: `pc2008_mod/docs/PC2008_RESUME.md`.
- Private canonical resume: [`AD010/hulk-cloud/main/research/2026-12-05/pc2008/PC2008_RESUME.md`](https://github.com/AD010/hulk-cloud/blob/main/research/2026-12-05/pc2008/PC2008_RESUME.md).
- Latest observed section in that private resume: `tank403` (latest archive catalog and destruction-audio verification). It supersedes older `364`, `365`, `372`, `386`, `392`, `393`, and `402` snapshots where they conflict.
- Latest recorded offline counters in `tank403`: 818 physical dependency graphs, 471 direct resource chains, 403 structural chains. These are offline evidence, not live game integration or gameplay completion.
- The original PC Bridge is x86/Win32/D3D9. Keep its original PC executable ABI, resource resolver, ASI/DLL architecture, and PC asset index semantics. Do not feed Xbox XEX callsites or raw Xenos shader bytecode into the PC D3D9 runtime.
- `pc2008_mod/bridge/IMPLEMENTATION.md` documents the current ASI framework and its limitations. File redirection is not a completed Xbox asset port: Xbox-only texture/TexStream types, full shader translation, materials, geometry, Havok lifecycle, and real gameplay still require verified integration.
- Do not promote an offline candidate archive, shader bank, model bank, or synthetic test to an installable/gameplay-validated mod.

## Separate Retail Bridge Advance-series research checkpoint

- ChatGPT Library file: `Hulk_Retail_Bridge_SHARED_HANDOFF_499.md` (latest located in Library on 2026-12-12).
- Advance499 checkpoint SHA-256: `07603c3051e7f30d270aafbb7e43602b85e20844ce642449bb056c5eaa86774b`.
- Advance499 is additive experimental research, **not installable**. It reports 2574/2597 VS candidates, 1800/2597 PS candidates and 1788 interface-screened pairs, but no GPU validation, no Windows/gameplay validation, no ASI update, and no promotion to the active retail archive set. The active retail Advance485 package remains unchanged in that handoff.
- The private `retail-bridge-452` branch was observed at `374d09a1b42a39d4557b2de6eae6f92cf91ca5fd`; do not mistake that old branch name/HEAD for the later Library Advance499 checkpoint.
- Search the Library for a later `Hulk_Retail_Bridge_SHARED_HANDOFF_*` before using Advance499 as current.

## Evidence and implementation discipline

- Distinguish **source inspection**, **unit/regression tests**, **Windows compilation**, **GPU readback/capture**, and **actual gameplay/visual acceptance**. They are different evidence levels.
- Every claimed fix must identify source path/function, defect, root cause, patch, exact tests executed, tested commit, and result.
- Do not reuse a historical log/capture as current evidence unless its executable/build identity matches the source revision under test.
- Do not weaken fail-closed validation, invent guest ABI/layouts, invent shader mappings, or substitute placeholder shaders/resources.
- Before restoring a private artifact, verify its exact manifest and SHA-256. Restore missing authenticated bytes; do not regenerate completed extraction or conversion work.
- Preserve concurrent commits. Re-fetch current HEAD before writes; never force-push, reset, or overwrite unexpected work.
- Keep proprietary game data and generated game-derived payloads out of the public source repository.
- No duplicate project copies, new repositories, parallel workflows, or unrelated experimental directories.

## Windows build #479 failure root cause — 2026-12-13

Run #479 (`49087828424`) failed in the pre-build source-validation step, not in compilation. The safe reporter identified `ci/test_hulk_xex_context_bridge.py::test_direct_xex_mode_owns_capture_and_replay_gates`: it still asserted that `eor_xex_host_bridge.cpp` must not contain `ActivateDirectEor()`. That expectation predated the explicit persistent activation API in `fe01de4e`. The test now distinguishes the per-call capture callback, pure Build function, explicit Enable function and Disable function; it asserts that only the Enable function performs persistent activation and that Build/callback do not. The corrected source gate is now expected to run in the next existing push-triggered validation.

## Windows build #478 failure root cause — 2026-12-13

Run #478 (`49086199722`) passed the Windows source-validation step, private input authentication and USA XEX hash verification, then failed during the build's source-only Python tests. The safe compiler reporter identified `ci/test_hulk_present_hook_profile.py:22`, test `test_only_frame_end_has_correct_front_buffer_argument`. The test's `PROFILE` path still pointed to `native_port/hulk_native_x_profile.ini`, while the tracked file and CMake profile path had already moved to `native_port/dev/legacy_native_x/hulk_native_x_profile.ini`. The test now reads the relocated legacy-only profile, and `ci/test_hulk_native_port_workflow.py` asserts that this regression file and CMake agree on the new path. No renderer or game source change was implicated by #478.

## Windows build #477 diagnostic reporter regression — 2026-12-13

Run #477 (`49085046391`) passed source validation and both private input-authentication steps, then failed in `BUILD_WINDOWS.ps1`. Its safe reporter identified `test_safe_traceback_frame_for_assertion_errors` as the failing source test. Inspection confirmed two defects in that test path: the fixture encoded literal backslash-n sequences rather than actual traceback line breaks, and `PUBLIC_TRACEBACK_FRAME` used over-escaped raw-regex tokens (`\\b`, `\\w`, etc.), so it did not match ordinary Python traceback frames. The reporter regex now uses actual regex metacharacters and Windows path separators; the fixture now supplies real line breaks and a raw Windows path. The full test still requires a Windows rerun; no reporter pass is claimed until then.

## Windows build #475 fixture failure — 2026-12-13

Run #475 (`49082700447`) passed the Windows source-validation step and private input authentication, then failed during `BUILD_WINDOWS.ps1`. Its last reported command was `ci/test_gen_native_x_hooks_probe.py`. The test constructs a synthetic profile at `root/dev/legacy_native_x/hulk_native_x_profile.ini` but did not create its parent directory after that file was moved from the temp root. This deterministically raises `FileNotFoundError` at the first `write_text`. The fixture now creates `profile.parent` before writing. This fix is committed separately because it is not among the currently configured build-trigger paths; it has not yet been run on Windows CI. The private diagnostics ZIP was not downloadable through the available GitHub connection, so the complete underlying traceback remains private.

## Direct XEX host-service activation boundary — 2026-12-13

`HulkNativeBuildXexHostServicesV1` remains a pure callback-table constructor. A new explicit `HulkNativeEnableXexHostServicesV1` activates `xex_runtime::DirectEorSourceCallsActive` only after the XEX runtime accepts the table. This matters because `StartNativeEorHost` checks `CaptureEnabled()` before creating the Vulkan host, while each guest callback temporarily enters `RunDirectEorSourceCapture`; a rejected callback restores the previously installed mode rather than disabling a live renderer. The mode regression now covers an unhandled dispatch while the persistent host-services mode is active. This is the activation API and state test only; `GameInfo.window` has not yet been wired to call Build → XEX Install → Enable → Start host, and the ReX-free capture translation unit is still an outstanding integration gate.

## XEXRecomp physical-memory alias correction — 2026-12-13

The pinned SDK's `runtime/kernel/memory.cpp` implements `VirtualFromPhysical(pa)` as `0xA0000000 | (pa & 0x1FFFFFFF)`, with a 512 MiB physical-memory window. The previous EoR `ReadOriginalPhysical` used the transitional ReXGlue alias at `guest_base + 4 GiB`; that is not valid for an XEXRecomp `mem::Base()`. `PlanXexPhysicalGuestAddress` now bounds the physical span and translates it to `0xA0000000 + pa`. `ReadOriginalPhysical` selects this alias only while `xex_runtime::DirectEorSourceCallsActive()` is true; otherwise its established ReX base-plus-4-GiB behavior is preserved. `ci/eor_guest_memory_range_test.cpp` covers beginning, end, zero-size, out-of-range and overrun cases; `ci/test_hulk_xex_context_bridge.py` checks that the direct XEX mode routes through this helper and never uses the ReX alias in that branch.

This removes one concrete incorrect-memory-read path, but it does not prove the XEX host-services table is installed. `xexrecomp_port/README.md` was corrected: SDK HLE wrappers already contain `DispatchSourceCall`, but `HulkXexNative` still does not link the EoR host/capture/GPU libraries or install the callback from `wWinMain`/game-info before `kernel::Boot`. Unified runtime linkage and gameplay are not complete.

## Vulkan Xenos gamma-target capability gate — 2026-12-13

VulkanColorTransfer::Initialize now queries the selected physical adapter's R16G16B16A16_UNORM optimal-tiling format features and image-format properties for combined color-attachment, sampled-image and transfer source/destination usage. It records COLOR_ATTACHMENT, COLOR_ATTACHMENT_BLEND, SAMPLED_IMAGE, image-usage success and supported sample-count bits. DiligentSceneTargets::PrepareImpl checks every gamma color owner at its exact graph sample count and also requires the 1x resolved/present target before any image allocation. Unsupported adapters now fail gamma target setup before CreateTexture; they are no longer treated as supported merely because allocation happens to return a texture.

xenos_cube_gamma_curve_test.cpp adds positive and negative capability-selection cases for 1x/2x/4x/8x, missing blend/sample/attachment/combined usage, and missing exact sample counts. ci/test_hulk_native_eor_link_coverage.py checks that the Vulkan queries and scene-allocation gate remain connected. This is an adapter capability gate, not yet a GPU runtime result on the user's RTX 5070 Ti; that requires running the build on that device and observing the supported/rejected sample configuration.

## Xenos gamma-present MSAA SPIR-V correction — 2026-12-13

The original `BuildNativeXenosGammaPresentSpirv` generator emitted the MSAA averaging scalar through `OpConstant` after entering the shader's `OpFunction` block. A direct `clang++` reproduction over the actual generator logic confirmed invalid module-scope ordering for 2x/4x/8x variants (the 1x path was unaffected). The generator now emits this constant before global `OpVariable` declarations. `xenos_cube_gamma_curve_test.cpp` now checks instruction ordering and fetch/average counts for 1x/2x/4x/8x variants. The same change also updates three obsolete helper-name assertions in `ci/test_hulk_native_eor_link_coverage.py`.

Focused local generator verification passed with `clang++ -std=c++23 -Wall -Wextra -Werror` for 1x/2x/4x/8x: all constants preceded global variables and functions, fetch count matched the sample count, and averaging appeared only for MSAA. This is a focused source-level test, not a `spirv-val` or Vulkan runtime result. The complete PowerShell source gate and Windows Release were not run in this environment.

## Single-branch enforcement status — 2026-12-13

- The repository owner requires `main` to be the only writable branch for all future chats, agents and workstreams. This includes `native_port/`, `pc2008_mod/`, XEX/PC decompilation, CI, tests and documentation.
- Policy document: `BRANCH_POLICY.md`. Agent instructions: `AGENTS.md`, `CLAUDE.md`, this index and `README.md`.
- Executable enforcement: `ci/require_main_branch.py`; regression coverage: `ci/test_main_branch_policy.py`. Both `native_port/BUILD_WINDOWS.ps1` and `ci/run_hulk_source_preflight.py` invoke the guard and policy tests before their normal work.
- Policy commit: `2b09d3d3c74c031965dab5d690d0a4edfe10cf89` ("Enforce one shared main branch across all project sessions"). Eight isolated policy unit tests passed. This is **not** a full source-preflight or Windows Release result.
- The historical shader-cache/rectlist branch `work/2026-12-12-fix-native-shader-cache-rectlist` remains present at `bc53210a4f446d10980914fa258cfcf729cb0623`; it has zero unique commits relative to current `main`, and no matching PR was found. It has not been deleted because this GitHub connection has no branch-ref DELETE capability. Do not work on it or claim it is removed.
- Other non-main refs were not all reviewed for unique content or active dependencies and must not be deleted in bulk. The available connection also does not expose branch-protection/ruleset mutation. No server-side restriction has been installed; only the committed policy and executable guard are present.
- Actions run `49029094073` (#468) completed successfully on `bc53210a4f446d10980914fa258cfcf729cb0623`. It does not validate the later structural cleanup or the post-build test-path correction.
- **Source-preflight repair on 2026-12-13:** `ci/run_hulk_source_preflight.py` now targets the single existing `native_port` step `Validate NativePC source and build entrypoint`; `ci/test_run_hulk_source_preflight.py` now checks that extraction, the current manual target/job list, fail-closed parsing, exit propagation and `RUNNER_TEMP` binding. `AGENTS.md` no longer claims a nonexistent `source_preflight` workflow target. The copied Python files passed `py_compile` and all 8 source-gate unit tests in an isolated harness using a representative workflow fixture. The actual `main` YAML was separately checked: exactly one matching step, expected PowerShell metadata/indentation, 51 extracted script lines, no private release operations, and the three manual targets match the three job names. However, the full test module was not run from a real repository checkout, and PowerShell 7 plus the Windows C++ source checks were not run. This is **not** a green source gate. There is no source-only manual Actions target; `native_port` proceeds into private downloads and the game build. No current-main Windows build or GPU/gameplay result has been recorded.

## Mandatory first response in a new chat or agent session

Do not ask the owner to restate the project or upload old files before checking the sources above. First establish:

1. current public and private repository HEADs;
2. latest Library handoff/checkpoint for each workstream;
3. exact last completed and first unpassed implementation gate;
4. whether the needed original inputs already exist in Library/private storage;
5. what can be continued with currently available access.

Then continue the first unpassed gate. If access is genuinely missing, state the exact failed locator and permission boundary and continue independent work. Never respond with a generic “files/context are unavailable” when the repository or Library has not been searched.

## Important limitation

This index makes continuity durable and discoverable; it cannot force every new ChatGPT conversation or third-party agent to automatically load private Library files or inherit every connector permission. Each new session must read this index and resolve its private pointers. Do not promise automatic access where the platform has not granted it.


## 2026-12-21 — consolidated handoff documents

The following root documents were added to make the existing evidence navigable for a new engineer/agent. They summarize and link to existing records; they do not replace detailed resumes or private evidence:

- [MASTER_HANDOFF.md](MASTER_HANDOFF.md) — first-read handoff, repository identities, architecture boundaries, current build snapshot and continuation sequence.
- [RESEARCH_INDEX.md](RESEARCH_INDEX.md) — public/private evidence locations, dated research folders and evidence hierarchy.
- [DECOMPILATION_STATUS.md](DECOMPILATION_STATUS.md) — scoped known results and precise limitations.
- [BUILD_STATUS.md](BUILD_STATUS.md) — latest observed Windows Build #970 / run 50777161373 and what it does and does not prove.
- [KNOWN_BLOCKERS.md](KNOWN_BLOCKERS.md) — conservative list of unpassed or unverified integration gates.
- [NO_REPEAT.md](NO_REPEAT.md) — mandatory reuse-first protocol for all agents.

**Snapshot identities:** public `main` was `1113e2a49c8df9c94c24f71e43f4721c836601b6` before these documentation commits; private `AD010/hulk-cloud/main` was observed at `be93df685af717edc0dab01f682dfdfc64610436`. Re-fetch both branches before continuing. The six documentation commits are recorded in the public Git history after the snapshot.

The December 21 private PPC segment allocator and provider cursor work is research/test evidence only; it does not establish native Havok/game runtime integration. The successful Build #970 proves the configured compile/package job only, not a complete EoR game frame or gameplay acceptance.


## 2026-12-21 — USA segment allocator instruction matching

Added [USA_SEGMENT_ALLOCATOR_MATCHING_2026-12-21.md](native_port/analysis/USA_SEGMENT_ALLOCATOR_MATCHING_2026-12-21.md). This is a source-addressed reverse-engineering checkpoint on the existing authenticated mapped USA image, not a new extraction and not a native runtime implementation.

- Raw mapped PE SHA-256: `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`; reconstructed loaded image SHA-256: `26a3e4fdf913e09c0b58b847b9104e6a3a3bf769ab7d7374d1812b4924952e05`.
- Matched the segment allocation path `0x824D4358`, region metadata provider `0x824D2EC8/0x824D30B0`, descriptor adjust/merge `0x824D34B8`, free-range update `0x824D38C0`, segment initialization `0x824D41F0`, and decommit `0x824D4598`.
- Confirmed the two high-level free call paths: `0x824D622C → 0x824D62D8` and `0x824D655C → 0x824D658C`, passing through `0x824D34B8` before the conditional decommit.
- The private bounded-execution fixtures already cover segment create, metadata allocation, retry/exhaustion and commit rollback. Their direct decommit cases still do not execute the authentic higher-level free path. Do not count them as full free/decommit lifecycle verification.
- `eor_allocator_pool_core.h` and the native Havok heap are different allocators; they do not implement this segment manager. A Win64 source-derived implementation and its caller-level differential tests remain open.
- The current direct executable still embeds and executes translated PPC guest code and has XDK/XAM/kernel compatibility. This matching result does not satisfy the owner's Xbox-independence acceptance criteria.


## 2026-12-22 — direct NativePC FMOD/XAudio2 update service connection

The direct XEXRecomp host now starts and configures the existing native FMOD/XAudio2 observation/output service against the same authenticated USA asset root. The direct PPC hook wraps the source-verified USA EventSystem update at `0x82841DB0`: it captures a verified update stamp, calls the original guest body exactly once, then passes the post-call state to the native adapter. Shutdown disables the service with the host lifecycle. Original guest FMOD playback remains authoritative; no guest event or playback function is replaced by this hook.

Source-level regression checks cover the direct hook order and host start/configure/stop wiring. Windows compilation/build and actual audio playback remain pending the current Actions run and in-game validation.


## Direct FMOD source-integration correction — 2026-12-22

The 2026-12-21 direct runtime audit was corrected after full-tree inspection. The direct host already starts/configures/stops the native FMOD service, and `native_port/recompiler/src/game/fmod_hooks.cpp` wraps the source-authenticated USA EventSystem update `0x82841DB0` with capture → original PPC call once → finish. `ci/test_hulk_xex_eor_bridge_source_ownership.py` checks this and is run by the existing Windows workflow. This is source integration, not proof of a live audio pass or replacement of all guest XMA/XDK audio. See the superseding section in `native_port/analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md`.


## Latest verified Windows source build — 2026-12-22

Build #974 / Actions run `51113975501` succeeded on source `7c106034282bc119165214c577b9e5742f248632`. The current `main` `9cd278950a1862fe99359fbacd60a04220ed8fb9` differs from that build only by documentation changes, so current C++/CMake source is Windows compile/package verified. The job includes the direct FMOD update wrapper added in `native_port/recompiler/src/game/fmod_hooks.cpp` and its source ownership guard. It still does not launch the game or prove Draw/Present/gameplay. See [BUILD_STATUS.md](BUILD_STATUS.md) and the superseding evidence in [DIRECT_RUNTIME_AUDIT_2026-12-21.md](native_port/analysis/DIRECT_RUNTIME_AUDIT_2026-12-21.md).


## 2026-12-22 — corrections to the December 21 direct runtime audit

The source-level `DIRECT_RUNTIME_AUDIT_2026-12-21.md` is a historical snapshot. Two of its identified integration gaps were closed after the audited `098dafe46c13d02601ebd3e2de6ff0bfa0b050e5` revision. Do not carry those two gaps forward as current blockers:

1. **Original target-content history is wired into live owners.** Commit `33edce3c49` adds `gpu::PresentedOriginalTargetContentStore` to `AutomaticEorOwner`. `Accepts()` and the live terminal-contract path pass only the retained history into `OriginalTargetContract`; the ordinary executor path and the live `FinishLive` path record it after the executor reports `NativeFrameSubmission::Submitted`, and invalidate it on failed/ambiguous submission. Recreated scene owners are not authorized to inherit history from the retired owner. `ci/eor_original_target_graph_test.cpp` now covers failed submission invalidation, successful record/inheritance, incompatible resize and failed content proof. This change is included in the source revision used by Build #974.

2. **The native FMOD update service is connected to the direct XEX host.** Commits `4ba24f7e91` and `6461824556` connect the service and correct the guest owner/return ABI; `7c10603428` moves the verified USA EventSystem update wrapper into `native_port/recompiler/src/game/fmod_hooks.cpp` and extends the source ownership check. The direct host starts/configures the native service against the authenticated USA asset root and stops it on shutdown. The wrapper captures state, calls the original guest body exactly once, then finishes the native update. Build #974 compiles this source. This remains source/compile evidence, not proof of live audio playback or complete replacement of XMA/XDK audio.

These corrections do **not** close the first-frame gate. Build #974 still did not launch `incredible_hulk.exe`; no current-revision authentic guest Draw plus successful EoR Vulkan Present, gameplay, visual acceptance, Havok world/solver/TLS, menu, camera, save/reload or full Xbox-runtime removal is established. The December 21 manual startup log is not bound to the #974 executable hash and has no exception, trap or process exit record. The unresolved import intersection must not be treated as a proven termination cause.



## 2026-12-22 — USA missing-XAM caller ABI recovery (CP287)

Private research pointer: `AD010/hulk-cloud/main/research/2026-12-22/usa_missing_xam_callsite_abi_287/STATIC_REVIEW.md` (private commit `d46c3e54f3e41ddc028d9dfe7744ed1ffcdda071`). It disassembles the exact 11 direct PPC `BL` callsites from the 2026-12-21 startup-log / CP286 intersection using the existing SHA-verified USA mapped image; no new extraction.

Confirmed caller-side details include: `XNetLogonGetMachineID` receives a stack output-area pointer in `r3`; after the call, `cmpwi r3,0; bt 0,...` tests CR0.LT, so a negative status enters the error path (zero is **not** treated as the error case). `XamUserGetOnlineCountryFromXUID` and `XamUserGetMembershipTierFromXUID` receive the same 64-bit XUID from `r3`, with low-byte results stored at object offsets `+8` and `+0x1C`. `XamParseGamerTileKey` receives one input key pointer and three output pointers; its selected outputs feed two `XamReadTileToTexture` calls. Both tile-read callsites match the secondary eight-argument prototype shape, with 64-bit tile ID in one PPC GPR. Message-box forwarding preserves `r3`–`r10` plus the ninth stack argument. The `Refresh` calls have distinct argument forms and are not assigned guessed semantics.

Xenia is only a secondary ordinal/signature crosswalk here. Its `XamParseGamerTileKey` and `XamReadTileToTexture` examples are explicitly stub-like and their fabricated marker/white-fill behavior is not copied. Five of the eleven direct caller sites still have no containing `.pdata` range, and the import calls' runtime reachability is not established. This does not prove that a missing import caused the old startup log to stop.



## 2026-12-22 — pinned XEXRecomp gap-fill and missing-import pointer scan (CP288–CP289)

Private research pointers:

- CP288: `AD010/hulk-cloud/main/research/2026-12-22/xexrecomp_gapfill_coverage_288/STATIC_REVIEW.md` (private commit `9b3354d8a3f3ee774a0e202aa44cc122d0e957b0`).
- CP289: `AD010/hulk-cloud/main/research/2026-12-22/missing_import_pointer_scan_289/STATIC_REVIEW.md` and `verify_missing_import_indirect_refs.py` (private commit `50cc3b7447cf1fad182b63f1ccce67273f5b3e3d`).

CP288 verified the exact pinned XEXRecomp revision used by the current CMake build (`f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e`). The Hulk USA profile scans `.xidata`, `.text`, and `PSFD00`; pinned analyzer defaults are `gap_fill=true` and `pointer_seeds=true`. Therefore a callsite outside decoded `.pdata` ranges is not necessarily absent from generated PPC code: the analyzer's later `GapFill()` can discover remaining decodable instructions. The exact Build #974 generated function mapping was not available, so no per-address generated-output claim is made.

CP289 used the same SHA-verified mapped PE and rechecked all 38 imports logged unresolved by the supplied December 21 startup log. It reproduced 11 direct relative PPC `BL` callsites across eight XAM imports, found zero exact 32-bit thunk pointers in non-executable PE sections, and zero adjacent `lis` + `addi/ori` thunk-address pairs in executable sections. These are bounded negative static scans, not proof that the remaining 30 imports are unused; split pointer constructions, relative-offset tables, loaded indirection, API lookup, `bctrl`, and data-driven dispatch remain outside scope. The scans do not identify a startup termination cause.

Correction retained from CP287: `XNetLogonGetMachineID` callers test CR0.LT (`bt 0`) after `cmpwi r3,0`; negative return statuses enter the error path. Zero is not treated as the error condition.



## 2026-12-22 — USA XDK DrawVerticesUP replay gate audit (CP290)

Private research pointer: `AD010/hulk-cloud/main/research/2026-12-22/xdk_draw_entry_xrefs_290/STATIC_REVIEW.md` and `verify_xdk_draw_entry_xrefs.py` (private commit `69e5adb6671ceefeca5d155cdaa15d3060201f73`).

The current direct capture path deliberately rejects `DrawVerticesUP` from full Vulkan replay: `CapturePpcDrawWithContext` marks the frame incomplete for that kind, `ValidateOriginalTimelineImpl` rejects it, `MatchesOriginalXdkDraw` says “Never accept UP”, and the native resource resolver has no UP-owned source-geometry decoder. If an actual Present epoch contains one such Draw, that epoch cannot be accepted by the ordinary all-or-nothing replay path.

However, a bounded static scan of the existing USA mapped PE found no direct B/BL, exact `.xidata` veneer, adjacent `lis`+`addi/ori` construction, or non-`.pdata` exact pointer references to `0x8288D908` (`DrawVerticesUP`), `0x8288DF30` (`DrawVertices`) or `0x8288E318` (`DrawIndexedVertices`). It recognized 32,657 exact `.xidata` veneers. This does not rule out dynamic vtables/computed pointers or prove the methods are unused. Therefore UP is a **conditional known replay blocker**, not an evidenced first-frame cause. Keep the fail-closed gate until a runtime frame record demonstrates `up > 0` or a source-proven caller is recovered. Do not remove the guard alone.

