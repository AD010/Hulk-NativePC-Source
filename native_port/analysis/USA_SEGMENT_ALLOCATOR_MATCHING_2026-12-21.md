# USA PPC segment/virtual-memory allocator — instruction matching

> **Evidence correction — 2026-12-30.** This file contains historical instruction notes produced before the restored-image layout was correctly understood. The authenticated mapped.bin produced by ci/restore_usa_mapped_image.py is already laid out at RVAs. Any prior .text, allocator-entry, manager-table or ABI claims derived by reading PointerToRawData as if it were the restored byte offset are superseded by the correction at the end of this file. Treat earlier CP283–CP325 function labels and scenario counts as unverified until the harness entry PC/register state and code bytes are replayed against the exact SHA-pinned mapped image. The current public audit intentionally verifies only exact bytes/PData ownership for disputed addresses; it does not assign allocator roles.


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


## Corrected USA mapped-image and allocator evidence status — 2026-12-30

The previous CP283–CP285 owner-map correction in this document was itself based on the wrong PE layout. It treated the restored mapped.bin as a raw on-disk PE and copied section bytes from PointerToRawData to RVA. That reconstruction is invalid for this artifact. ci/restore_usa_mapped_image.py decrypts/decompresses the XEX basic blocks into an image already laid out at RVAs. The trusted input is:

- Original USA XEX SHA-256: 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0.
- Restored mapped image SHA-256: aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
- Restored mapped image size: 21,594,112 bytes.
- PE ImageBase: 0x82000000; SizeOfImage: 0x0140E200.
- For disassembly, section bytes are read at mapped_image[RVA:RVA+VirtualSize]; PointerToRawData is metadata for the original PE layout and is not the source offset of restored .text bytes.

### Exact disputed addresses now checked against the restored RVA-mapped bytes

| VA | BE instruction word | Decoded observation | Embedded PData owner |
|---|---:|---|---|
| 0x824D2EC8 | 0x2B0B0000 | instruction word only; no semantic label | 0x824D2EA8..0x824D2F78 |
| 0x824D30B0 | 0x4E800421 | bctrl | 0x824D3088..0x824D30C4 |
| 0x824D31D0 | 0x419A0070 | conditional branch | 0x824D3120..0x824D32E8 |
| 0x824D34B8 | 0x7CBD2B78 | register move | 0x824D3490..0x824D3510 |
| 0x824D38C0 | 0x807C0008 | load word | 0x824D3848..0x824D38F4 |
| 0x824D41F0 | 0x9421FF50 | stack-frame store | 0x824D41E8..0x824D429C |
| 0x824D4358 | 0x3B7BFFF8 | add-immediate instruction | 0x824D42B8..0x824D437C |
| 0x824D4598 | 0x91230008 | stw r9,8(r3) | no PData owner |
| 0x824D4900 | 0x83DF0008 | lwz r30,8(r31) | 0x824D48D0..0x824D4934 |
| 0x824D5790 | 0x91430004 | store-word instruction | no PData owner |
| 0x824D5798 | 0x4E800020 | blr | no PData owner |
| 0x824D57A0 | 0x48001F28 | non-link branch to 0x824D76C8 | no PData owner |
| 0x824D6160 | 0x7CA32B78 | register move | 0x824D6140..0x824D61A0 |
| 0x824D6168 | 0x917F0000 | store-word instruction | 0x824D6140..0x824D61A0 |
| 0x824D76C8 | 0x7D8802A6 | mflr r12 at the PData start | 0x824D76C8..0x824D779C |

These are deliberately byte and PData observations only. A PData range does not prove that no leaf entry exists inside it, while a prologue-looking sequence at an arbitrary instruction does not prove an independent callable function. Neither rule alone establishes the owner ABI or an allocation/free operation.

### Retraction of previous allocator claims

The following conclusions previously recorded in this file are withdrawn because they relied on the invalid raw-to-RVA reconstruction:

- 0x824D4900 as the manager constructor with the alleged constructor argument tuple.
- 0x824D5798 as a user-block allocation entry, and the claimed r3/r4/r5 allocation ABI.
- 0x824D6168 as a user-block free entry and its claimed direct callers.
- 0x824D4598 as the segment decommit entry and its claimed r3/r4/r5 extent ABI.
- The exact 64-slot table expression and the claims that manager+0x60 begins that table.
- The claim that CP283–CP285 exercised the complete genuine constructor → user allocation → user free lifecycle.

The private CP283/CP284/CP285/CP325 scripts/results are bounded replay records, not proof of a NativePC allocator implementation. Until each harness's initial PC, guest register state, stack/return shim, and instruction bytes are replayed against this exact RVA-mapped input, their allocation/decommit scenario counts must not be used as ABI conformance evidence. The modeled NT import callbacks also do not prove Windows VirtualAlloc/VirtualFree semantics or concurrency.

### Current implementation boundary

The public audit ci/audit_usa_segment_manager_targets.py now:
1. authenticates the whole restored mapped image by SHA-256 and exact size;
2. reads .text and .pdata at RVA offsets;
3. checks the exact instruction words and PData owners listed above;
4. makes no allocator function-role or ABI assignment for those disputed addresses.

No native EoR segment manager is implemented or live-wired. NativeHeap, NativeHavokBackend, the fixed-size slab allocator, and the separate eor_original_vm_* research paths must not be substituted for it. Further port work requires recovering the real allocation/deallocation owner, indirect dispatch, manager construction, register/stack ABI, and Windows VM boundary from the verified mapped image. The NativePC product gates (WinMain, independent scene-to-Draw, authentic Present, complete Havok world/solver, UI/input/audio/save, no-Xbox PE closure, and gameplay acceptance) remain open.
