# USA PPC segment/virtual-memory allocator — instruction matching

Date: 2026-12-21  
Target: pinned The Incredible Hulk Xbox 360 USA PE, continuing the existing checkpoint; no retail XEX, ARC, IND, XEXP or other asset was re-extracted or modified.

## 1. Input identity and address correction

The analysis uses the already extracted USA PE from the private decompilation checkpoint:

- Extracted PE SHA-256: `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`
- Reconstructed loaded image SHA-256: `26a3e4fdf913e09c0b58b847b9104e6a3a3bf769ab7d7374d1812b4924952e05`
- Machine: PowerPC32/BE, image base `0x82000000`, SizeOfImage `0x0140E200`.

The original raw PE section table must be applied before disassembly. In particular, `.xidata`, `.text` and `PSFD00` have a `+0xBA00` raw-offset-to-RVA correction; `.data` has `+0x12000`; `.rdata` and `.pdata` have no correction. Running `llvm-objdump` on the reconstructed flat loaded image as if it were still a PE gives misleading instruction bytes because the PE header still describes the original raw-file pointers. For this analysis, the verified loaded `.text` range was extracted at VA `0x821B2000` and disassembled through a minimal ELF32 big-endian PPC wrapper that assigns the section that exact virtual address. Extracted `.text` SHA-256: `f0d06fa50abc0f53a4e1b770e7cad4df7c600e5dcffa70db10387a4dd8aa664c`.

All function addresses below are loaded-image VAs, not raw-file-offset aliases.

## 2. Recovered function map and call graph

| Loaded VA | Recovered role | Evidence |
|---|---|---|
| `0x824D2EC8` | Region/metadata-page acquisition | Calls `NtAllocateVirtualMemory`; maintains the region-manager lists. |
| `0x824D30B0` | Attach or obtain a free range descriptor | Searches the manager's range list; obtains metadata from `0x824D2EC8` when needed. |
| `0x824D31D0` | Find a suitable descriptor/range | Called from the segment allocation path and descriptor path. |
| `0x824D34B8` | Adjust/split/coalesce neighbouring block descriptors | Updates descriptor links, size fields, bitmap/list state and manager accounting. |
| `0x824D38C0` | Return/link a free range and update its accounting | Called from allocation, merge and decommit cleanup paths. |
| `0x824D41F0` | Initialize a newly committed segment descriptor | Writes the segment record and its range metadata; calls `0x824D30B0` and `0x824D38C0`. |
| `0x824D4358` | Main segment allocation | Searches up to 64 segment slots; falls back to reserve, commit and initialization. |
| `0x824D4598` | Decommit eligible interior pages of a segment | Calls region acquisition and `NtFreeVirtualMemory` with decommit type. |

The main path is not an isolated function. The recovered edges include:

- `0x824D4358 → 0x824D31D0 → 0x824D34B8 → 0x824D38C0` for reuse of an existing free range.
- `0x824D4358 → NtAllocateVirtualMemory → 0x824D41F0 → 0x824D30B0 → 0x824D2EC8` when a new segment and its metadata are needed.
- `0x824D4598 → 0x824D2EC8 → NtFreeVirtualMemory → 0x824D30B0` on its decommit path, with the failure path returning through `0x824D38C0`.
- The higher-level free paths call `0x824D34B8` at `0x824D622C` and `0x824D655C`, then conditionally call `0x824D4598` at `0x824D62D8` and `0x824D658C`.

The direct relative-branch scan of the loaded `.text` found 13 direct `bl` callsites to `NtAllocateVirtualMemory` (`0x821ABE20`), 11 to `NtFreeVirtualMemory` (`0x821ABE50`) and 4 to `NtQueryVirtualMemory` (`0x821ABE90`). This is a direct-`bl` census only; it does not count `bctrl`, tail branches, function pointers or runtime reachability.

## 3. PPC ABI and allocator behavior

### 3.1 Main segment allocation — `0x824D4358`

The prologue is real and the entry ABI is confirmed from the original instructions and its two direct callers:

- `r3`: manager pointer (copied to nonvolatile `r31`).
- `r4`: requested byte count (copied to nonvolatile `r28`).

The routine initializes a 64-slot scan. For slot index `i`, it computes `(i + 0x18) << 2` and loads/stores the pointer at `manager + 0x60 + 4*i`; the 64-entry segment table therefore occupies offsets `+0x60..+0x15C`. The separate pointer at `manager + 0x18` is the nested region manager used by `0x824D2EC8`, not the segment table. The saved synthetic allocator fixture's first segment descriptor at `manager + 0x60` is slot 0. For an existing segment, it checks the descriptor's current extent/available count, then asks `0x824D31D0` for a suitable range. A successful candidate is passed through `0x824D34B8` and `0x824D38C0` before its returned address is published.

When no existing segment works, the code checks the low manager flag bit represented by value `0x2`. It computes a reserve candidate from the requested size plus `0x10000`, applies the manager's recorded reserve bounds, and calls the NT allocation import with:

- reserve: `AllocationType = 0x60002000`, `Protect = 4`, debug argument `0`;
- retry: on failure, halve the candidate while preserving the required minimum;
- commit: `AllocationType = 0x60001000`, `Protect = 4`, debug argument `0`;
- rollback after a failed commit/initialization: `NtFreeVirtualMemory` with `FreeType = 0x8000`.

The newly committed region is passed to `0x824D41F0`, which constructs the segment descriptor, writes the manager slot and links the initial free range. This is the segment allocator, not the separate fixed-size object pool.

### 3.2 Region metadata — `0x824D2EC8` and `0x824D30B0`

`0x824D2EC8` operates through the nested object referenced at `manager + 0x18`. Its linked metadata is maintained around the nested object's `+0x48` and `+0x4C) fields. If an existing metadata region has room, the routine commits another `0x10000` bytes with allocation type `0x60001000). Otherwise it reserves `0x100000) bytes with `0x60002000`, commits the first `0x10000) bytes with `0x60001000`, and creates a chain of 16-byte metadata nodes. If the initial commit fails, it releases the reservation with `0x8000`.

`0x824D30B0` searches the manager's free-range list beginning at `manager + 0x38`. It can consume or split an existing range descriptor; when it needs a new metadata descriptor it calls `0x824D2EC8`. On the new-descriptor path, the routine writes the range fields and links the descriptor into the manager's list while updating the descriptor count/high-water fields. The exact semantic names of every field remain intentionally unresolved.

### 3.3 Descriptor adjustment — `0x824D34B8`

The observed input contract is:

- `r3`: manager;
- `r4`: descriptor being adjusted;
- `r5`: pointer to a 32-bit size/count value, which the routine may update;
- `r6`: caller-supplied mode/flag (the recovered higher-level free paths pass zero).

The body derives an adjacent descriptor from the 16-bit extent field, checks descriptor state and extent bounds, unlinks/relinks doubly linked nodes, updates the manager's free-unit accounting at `+0x30), and updates the small-range bitmap/list structures where the corresponding flag and size thresholds apply. It handles both the previous and next adjacent descriptor sides; this is why replacing it with a single free-list push would not preserve source behavior.

### 3.4 Free-range insertion/coalescing — `0x824D38C0`

The routine receives the manager in `r3`, a descriptor in `r4`, and an extent/count in `r5`. The first accounting operation adds `r5` to the manager counter at `+0x30`. It resolves the owning segment through the descriptor's owner/index byte and the 64-slot table, then updates descriptor linkage and range metadata. This is a shared cleanup primitive reached from allocation, descriptor merge and decommit failure/success paths; it is not interchangeable with the fixed-size slab pool.

### 3.5 Segment initialization — `0x824D41F0`

The initializer writes the source segment-record layout rather than allocating a C++ object with a guessed layout. Confirmed written fields include 16-bit extent/count fields at `+0/+2`, owner/index and state bytes at `+4/+5`, a source magic value at `+0x10`, manager/region references at `+0x14/+0x18`, and base/extent-related values in the `+0x20..+0x30` range. The exact semantic names of all of these members have not been proven and should stay as offsets in a native translation until additional owners/callers confirm them.

### 3.6 Decommit — `0x824D4598`

The entry ABI is `r3 = manager`, `r4 = range descriptor`, `r5 = extent/count in 16-byte units` (not bytes). It computes 64-KiB boundaries and the interior range eligible for decommit, asks `0x824D2EC8` for the required metadata/region support, and calls `NtFreeVirtualMemory` with `FreeType = 0x4000` and debug argument zero. CP325 later confirmed this unit interpretation by resolving the caller's block through `0x824D34B8` before entering the decommit routine.

Ordering matters: after the NT call, the function links the returned descriptor into the nested manager chain and clears descriptor `+4/+8) before branching on the returned NTSTATUS. The successful and failed paths then diverge; the failure path calls `0x824D38C0`. A native implementation must retain this instruction order or prove an equivalent transactional rewrite against both paths.

The high-level callers establish the argument lineage. At `0x824D622C` and `0x824D655C`, the caller obtains/adjusts a descriptor through `0x824D34B8`; after the bounds checks it enters `0x824D4598` at `0x824D62D8` or `0x824D658C`. This is the real caller path that the next differential harness must exercise.

## 4. Existing bounded-execution evidence and its limits

The private checkpoint `AD010/hulk-cloud/research/2026-12-21/segment_allocator/` contains `run_segment_allocator.py`, `SCENARIO_RESULTS.json) and `STATIC_REVIEW.md`. Its recorded results are tied to the raw and loaded-image hashes above.

The harness starts at `0x824D4358). The disassembled prologue at that VA confirms this is a valid function entry, with `r3) copied to `r31) and `r4) copied to `r28); the previous suspicion that it started in the middle of a function was incorrect and is withdrawn.

The bounded harness uses Unicorn PPC32 big-endian mode because the available Unicorn PPC64 backend rejected the original `std/ld` host save/restore shim. It patches only that known shim to low-word `stw/lwz` equivalents at the helper and the two region-acquisition save/restore pairs; the allocator functions under test remain byte-identical. NT reserve/commit/decommit imports are modeled by a fixture. The 2026-12-21 fixture covers basic segment allocation, metadata-region creation, reserve retry/exhaustion, commit rollback, and direct decommit calls. It was superseded for caller-level decommit coverage by private CP325 on 2026-12-24. CP325 first executes the source resolver/coalescer `0x824D34B8` on the allocator return pointer, obtains the descriptor and its 16-byte extent count, and then calls `0x824D4598` with that exact pair. Six allocation and three decommit scenarios passed their bounded-interpreter assertions. The successful baseline decommit covered `0x50010000` for `0x10000` bytes; the injected failure case left the decommitted-range set empty; a larger commit floor produced a `0x20000` decommit. The older direct-call-only limitation is therefore closed for these fixture states, but not for every caller/flag combination, concurrency or live Windows behavior. The modeled kernel imports remain fixture boundaries; this is not a live game trace.

## 5. NativePC matching boundary

The existing `native_port/src/eor_allocator_pool_core.h` is a separate fixed-size pool/slab implementation matched to other USA routines (including `0x826E56B0` and `0x826B23E8`). It allocates small fixed-stride blocks from 4-KiB slabs. It is **not** the `0x824D4358` segment/virtual-memory manager. Similarly, `native_port/docs/NATIVE_HAVOK_MEMORY_PORT.md` describes a distinct host-native Havok heap. Neither can be cited as an implementation of this allocator.

The native implementation is still outstanding: preserve the 64-slot table at `manager+0x60`, range-descriptor split/merge semantics, the 16-byte metadata-node provider, reserve/commit/release/decommit boundaries, 64-KiB granularity, descriptor ownership/bitmap updates and NTSTATUS ordering. CP325 supplies caller-level decommit evidence for one bounded path; it does not provide a Win64 translation, a native runtime owner/call-site replacement, or proof that `NativeHeap`/`NativeHavokBackend` implement this manager.

## 6. Build/runtime status boundary

This reverse-engineering checkpoint does not make the current NativePC executable independent of Xbox code. The active direct build still translates and executes the embedded USA PPC guest image and supplies guest XDK/XAM/kernel compatibility. The current direct-runtime audit remains the authority for the live renderer, input, audio, settings, Havok and save integration gaps. No C++ runtime, import binding, workflow or Release configuration was modified by this research checkpoint. No Windows build or gameplay test was run here.


**Verified slot-address expression:** `0x824D4358` executes `addi r10,r30,0x18`, `slwi r10,r10,2`, then `lwzx r4,r10,r31`. With `r31=manager` and slot index `r30`, the pointer address is `manager + 0x60 + 4*r30`. `0x824D41F0` publishes through the same `(index + 0x18) * 4` expression. Thus `manager+0x60` is slot 0; offsets `+0x60..+0x15C` are the 64-entry table. `manager+0x18` remains the distinct nested region-manager pointer. This replaces the previous, incorrect slot-table interpretation.


## CP325 caller-level execution addendum — 2026-12-24

Private evidence: `AD010/hulk-cloud/main/research/2026-12-24/usa_segment_allocator_decommit_325/STATIC_REVIEW.md` and `result.json`. The bounded interpreter executed six allocation scenarios and three decommit scenarios against the authenticated loaded image. It exercised the original `0x824D34B8` resolver/coalescer before `0x824D4598`; the latter receives a 16-byte-unit count. Baseline allocation returned `0x50000050`, with a block extent of `0x27FB` units. Successful decommit covered `0x50010000` for `0x10000` bytes. The injected failure case did not mark any page range decommitted, and a larger commit floor produced a `0x20000` decommit.

This closes only the earlier gap about the fixture bypassing the higher-level resolver. It does not establish every manager constructor state, every slot/sentinel, indirect callback routing, concurrency, all NTSTATUS paths, Windows x64 behavior, or installation into NativePC. This remains bounded PPC evidence, not a native game-runtime implementation.


## CP283–CP285: full owner lifecycle and corrected USA heap address class — 2026-12-22

The earlier function map covered the segment provider and decommit helpers but did not include the complete caller-owned manager lifecycle. Private owner-replay checkpoints CP283–CP285 extend the evidence to the manager constructor and user-block allocate/free entries. They are based on the same authenticated USA XEX/mapped/loaded-image hashes listed above; no private image or game asset is copied into this repository.

### Constructor and user-block ABI

| Loaded USA VA | Source role | Confirmed entry contract / behavior |
|---|---|---|
| `0x824D4900` | Segment-manager constructor | Called by `0x824D29B8` at `0x824D2A5C`; arguments: `r3=2`, `r4=0`, `r5=0x00100000`, `r6=0x1000`, `r7=0`, `r8` points to a 0x30-byte configuration block. |
| `0x824D5798` | User-block allocation | `r3=manager`, `r4=flags`, `r5=requested bytes`; validates the 31-bit request domain, normalizes zero to one, applies manager alignment values at `+0x50/+0x54`, and uses 16-byte size units. |
| `0x824D6168` | User-block free | `r3=manager`, `r4=flags`, `r5=user pointer`; null is accepted. Ordinary allocations derive the block header at `user-0x10` before descriptor coalescing and bin/list insertion. |

The manager owns 128 intrusive small-bin sentinels beginning at `manager+0x180`, with four bitmap words at `manager+0x160..+0x16C`. The small-bin path covers sizes through `0x7F` 16-byte units (2,032 bytes); a returned user pointer is 16 bytes after its block header. Larger blocks use the sorted free-range path and can request 64-KiB commit/decommit operations. Special header flags can release a separately reserved range with `MEM_RELEASE`; they must not be treated as ordinary coalescing frees.

For ordinary small free, the source derives the bin from the 16-byte-unit extent, clears/sets the corresponding bitmap bit, and links the header through the bin's circular list. Large ranges are placed in the sorted large-range sentinel/list. The function calls the source descriptor split/coalescer `0x824D34B8` before the bin/list route; decommit is conditional and uses `0x824D4598`. The allocator and free entry both participate in the manager's critical-section lifecycle. The private replay models the kernel critical-section and NT VM boundaries; it is not evidence of a native Windows implementation.

### CP284/CP285 owner replay results

CP284 executed the original constructor, user allocation and user free entries with the original segment allocator, descriptor split/coalescing, free-range fallback and decommit routines. CP285 corrected the initial synthetic reserve address: CP284's `0xA1000000` fixture is in the Xbox physical-memory view and is not the canonical result for the title's null-base `X_MEM_HEAP` reserve. The corrected owner replay uses the Xbox virtual-heap address class `0x40000000..0x7EFFFFFF`, with 64-KiB reserve/commit granularity. This is still a modeled NT import boundary, not a Windows address guarantee.

The corrected CP285 replay passed six deterministic scenarios: three basic allocate/free sizes; 30 boundary sizes; five simultaneously held 0xE000-byte allocations; injected first-decommit failure and source fallback; second-commit failure with another reservation; and combined second/third commit failures with one allocation returning null. All successful allocations were subsequently freed, and the replay reported zero PPC memory faults. Two additional stress traces passed: 384 sequential allocate/free pairs across size/boundary values, and 96 simultaneously held mixed-size allocations. The 384-pair trace returned manager free units to 3,992; the 96-block trace ended at 28,538 units after segment growth, which is an observed retained-capacity state rather than a leak conclusion.

CP325 remains a separate bounded six-allocation/three-decommit fixture for the segment helper path with synthetic base `0x50000000`. Its 16-byte extent units and resolver-to-decommit result are useful corroborating evidence, but its synthetic base must not be mixed with CP285's corrected owner-path address class.

### Remaining native port work

These checkpoints establish bounded guest behavior for constructor, selected user allocate/free paths, reserve/commit/decommit and critical-section bookkeeping under a modeled single-thread runtime. They do **not** supply a complete Win64 implementation of this EoR manager. The direct or indirect owner dispatch into `0x824D5798` remains unresolved; the private audit found no direct `BL` or loaded literal pointer to that entry, so it must not be called unused. All manager flags/alignment modes, unusual block flags, fragmentation cases and concurrent interleavings are not proven. Real Windows `VirtualAlloc/VirtualFree` parity and integration replacing live guest memory-service callsites are outstanding.

Do not substitute `NativeHeap`, `NativeHavokBackend`, `eor_allocator_pool_core.h` or the separate `eor_original_vm_*` subsystem for this manager. Their recovered source roles/layouts differ. No segment-manager code is considered ported to NativePC until a native x64 implementation has source-matched allocation/free tests, Windows VM-provider coverage, and a verified native owner/call-site replacement.
