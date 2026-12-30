# Native x64 Havok memory foundation

## Scope

This is a new host-native Windows x64 memory subsystem for the eventual native Havok/game runtime. It returns real 64-bit host pointers and obtains segment memory from VirtualAlloc/VirtualFree on Windows. A POSIX page provider exists only to run the same C++ regression suite under GCC and Clang.

It is not a guest heap and does not reinterpret PPC addresses as Windows pointers. The x64 implementation now ports the recovered 32-bin size-class calculation, per-bin bitwise size trie, equal-size circular ring, best-fit traversal, boundary-tag coalescing, split threshold and larger-bin bitmap fallback. All tree links are native 64-bit pointers; original 32-bit object offsets and guest heap layout are not reused. This is a source-algorithm port, not a byte-identical guest object or a complete Havok runtime.

## Reverse-engineering basis

Private checkpoint CP241 in hulk-cloud recovered the original USA Havok 5.1 general heap and page backend from the pinned mapped image. The audited functions include:

- 0x828F08A8: general heap construction.
- 0x828EFD18 and 0x828EFC78: allocation entry and helper.
- 0x828EF358, 0x828EF5E8, 0x828EF6F8 and 0x828EF808: size-tree indexing, insertion, unlink and best-fit traversal.
- 0x828F0388 and 0x828F0470: free/coalescing and usable-size query.
- 0x828F00F8 and 0x828EF550: terminal collection and reset.

The checkpoint's differential suites ran 144 scenarios under GCC and Clang, including 14,740 client allocation/free pairs and 7,717,269 original PPC instructions. Those comparisons covered the recovered guest heap/page metadata and returned guest addresses. They did not validate a Windows x64 heap ABI and did not implement every OS provider/pressure/TLS behavior.

## Native implementation

NativeHeap currently provides 16-byte alignment, a 256-byte minimum chunk, native size_t overflow checks, real host pointers, OS-backed segments, a terminal top chunk, 32 source-derived free bins, exact source size-class boundaries, a bitwise size trie per bin, an equal-size ring with original FIFO reuse order, boundary tags, adjacent free-block coalescing, source-style best-fit reuse, empty-segment collection without relocating live allocations, thread-safe public methods and rejection of foreign, interior and already-freed pointers. The x64 block header is deliberately wider than the original 16-byte guest chunk header.

The block header is a new x64 structure. No field offsets are shared with the original 32-bit Havok heap.

## Validation

ci/eor_native_havok_heap_test.cpp covers source size-class boundaries, exact equal-size ring reuse order, basic allocation/reuse, boundary-tag merging, invalid and overflow pointers, collection of a fully free segment while another segment still owns a live object, deterministic fragmentation, payload integrity and concurrent allocate/free calls. ci/eor_native_havok_backend_test.cpp verifies all 33 source pool slots, 19 stride aliases, page refill, pool-wide LIFO reuse, spare-page collection and reset. ci/eor_native_havok_scheduler_test.cpp verifies fixed 60 Hz stepping, delayed-frame catch-up, reset/failure state and concurrent-call rejection.

The repository contains earlier host-side GCC/Clang sanitizer validation for the pre-trie allocator foundation. The 32-bin x64 implementation and its expanded tests require the current Windows clang-cl/MSVC CI run; the older sanitizer result is not evidence for this later code.

## Native per-thread cache owner

`NativeHavokThreadMemory` is now a separate x64 host owner layered over
`NativeHavokBackend`. It preserves the title's 17-row table (row zero remains
unused), the 512/8192 byte boundaries, the strict greater-than-8192 direct
path, retail cache limit 16, explicit provider batch calls with rollback on failed refill, batch-of-four refill, LIFO reuse, half-full
batch flush (including chunked cache release), 16-bit constructor clamping, and explicit current-thread install/clear. It also implements
the 16-byte owned header used by the aligned-allocation/free pair and validates
the owner record before releasing a raw allocation.

The class is deliberately not installed by an unverified game callback.
Its current-thread binding is an explicit host API and the test covers only
its allocator contract. For direct requests strictly larger than 8192 bytes,
the source `hkMemory::allocateChunk(size,class)` / `deallocateChunk(ptr,size,class)`
class argument now crosses `NativeHavokThreadMemory` and is retained by the
backend allocation record; a mismatched class or size is rejected on free.
The 8192-byte row and all cache refill/flush operations deliberately remain
unclassified because the recovered batch API has no memory-class argument.
The host heap still does not reproduce the source memory-class accounting,
listener propagation or class-specific provider diagnostics. The source
root/worker entry points, Havok task queue callbacks, and integration with a
native physics world remain separate gates.

The Windows direct build now compiles and executes
`eor_native_havok_thread_memory_test` alongside the existing native Havok
memory regressions. Passing this test proves this cache-owner model only; it
does not prove native worker dispatch, collision, constraints, contacts or
solver behavior.

## Not yet implemented

- Exact original size-bin tree/bitmap and guest allocation order.
- The fixed-region cursor provider and 26 MiB root-memory composition now have host implementations and source-derived regression coverage. What is still missing is wiring that context into the real root-thread/service lifetime and all native physics consumers; the test context is not yet the authoritative live-game memory owner.
- The source platform's exact OS backing allocation/reservation policy and its failure/pressure behavior; the host `NativeHeap` currently uses its own Windows segment allocator when no fixed provider is supplied.
- Memory-pressure listeners, source class-statistics propagation, provider exhaustion callbacks and full in-place growth/shrink recovery through the live root service.
- Original root-thread and worker entrypoint installation, OS worker creation, profile-context lifecycle, queue/task callback registration and continuation dispatch. The current owner exposes explicit host TLS install/clear but is not wired into the game's worker/task entrypoints.
- Full source provider memory-class semantics. The direct `>8192` route preserves and validates the supplied class in the backend allocation record. The `<=8192` cache/batch route correctly has no class argument, but the native host does not yet reproduce source class accounting, provider vtable/listener propagation or class-specific failure diagnostics.
- A proven nested stack-overflow/underflow lifecycle. The literal PPC body leaves `+0x24` and `+0x2C` unchanged; after nested underflow the host refuses a size-mismatched outer free rather than guessing.
- Native Havok object reference lifecycle, class constructors/destructors beyond serialized packfile ownership, collision agents, constraints, contacts, island updates and solver integration. Dataset-to-snapshot ingestion is connected; serialized guest identities are not solver-ready native objects.
- Binding this allocator to a fully native Havok/world implementation and removing all guest PPC/XDK dependencies from the final game runtime.

This is a verified memory foundation only, not a claim that Havok, complete game logic or the final native Windows game has been completed.


## USA Dataset-to-native-packfile ingestion — 2026-12-29
Nested resource IDs are not a global key. A complete scan of the pinned USA
DATASETS.ARC found:

| Group | Records | Distinct nested IDs | IDs present in multiple outer Datasets | Maximum copies |
|---|---:|---:|---:|---:|
| `Havoks` | 4,970 | 1,582 | 1,036 | 15 |
| `HavokMopps` | 2,918 | 1,018 | 701 | 15 |

For example, embedded Havok ID `0x56677D94` occurs under multiple outer
Dataset IDs (`0x005BB01E`, `0x658CF3BA`, `0xE795E16F`) with the same
packfile digest. Therefore NativePC deliberately does not auto-resolve an
outer Dataset from a nested ID alone. `LoadDatasetHavokImage` takes both
identifiers and resolves the nested ID only inside the caller-selected outer
resource; level/owner context must choose that outer resource.


The native original-ARC runtime now has a bounded reader for the two
source-verified Dataset owner envelopes:
The verifier is given the COMPLETE nested owner body (resource name, NUL,
big-endian payload size and packfile). The generic bounded envelope parser
extracts the packfile separately; do not pass only those bytes to
`DecodeOriginalMopp()`, because that function independently validates the
outer name/size/CRC contract.

MOPP entries additionally pass the source-specific `DecodeOriginalMopp()`
verifier before admission. That check validates the resource-name CRC, the
exact five-object root graph, seven local and four global relocation
descriptors, and the exact opaque instruction extent. The returned
`original_mopp` retains these verified roots and the bytecode span as owned
bytes; the instruction bytes are not endian-swapped or executed by ingestion.


- `Havoks`: three big-endian version halfwords (the complete USA corpus uses
  0,0,0), a NUL-terminated resource name, a big-endian packfile byte count,
  one boolean allocated-reader flag, then the exact packfile bytes.
- `HavokMopps`: a NUL-terminated resource name, a big-endian packfile byte
  count, then the exact packfile bytes; there is no allocated-reader flag.

`LoadDatasetHavokImage(dataset_resource_hash, embedded_resource_hash, kind)`
requires both the outer Dataset resource and the nested record ID. It selects
the exact `Havoks` or `HavokMopps` group, validates the complete nested
envelope, then passes the unchanged Xbox 360 packfile bytes and nested record
ID to `NativeHavokStore`. The returned image owns its serialized snapshot
and shared native heap. Invalid versions, names, flags, zero/oversized sizes,
truncation and trailing bytes fail closed.

The parser was checked against every body in the authenticated USA
`DATASETS.ARC`: 4,970 Havoks plus 2,918 HavokMopps, 56,925,456 total
packfile bytes, all three Havok versions zero and all 4,970 Havok allocation
flags set. GCC 14.2 and Clang 17 warning-clean builds both passed the full
7,888-record envelope-corpus replay; synthetic negative tests passed under
ASan/UBSan.

This connects nested Dataset records to the existing native packfile snapshot
store. It does not apply virtual-class finish routines to native host objects,
construct C++ `hkpRigidBody` instances, bind collision agents, or execute a
Havok solver.

## Native MOPP storage-mesh finish snapshot — 2026-12-29

The source `OriginalHavokStorageMesh510()` branch for one mesh subpart and
zero shape subparts is represented by a second immutable snapshot. It keeps
the normalized 64-byte source subpart and the source/storage/target offsets
relative to `__data__`. Derived fields use tagged `Scalar` or
`SectionReference` values: storage+8, +0x20, +0x2c and +0x38 are relocated
references in the current corpus, not plain integers or host pointers.

The conditions are independent. Source byte +1 is normalized from zero to
one; this chooses the reference at storage+0x2c for target+4, otherwise the
scalar at storage+0x44. Source byte +0x38 equal to one selects the scalar at
storage+0x14 for target+0x30; all other values select the relocated reference
at storage+0x20. Across all 2,918 USA MOPPs, the normalized +1 value is one
and +0x38 is two, so the current corpus uses both reference branches.
Synthetic tests exercise the alternate scalar branches. Shape tag 15,
reference count 1 and secondary-member offset 0x10 are preserved as source
semantics, without guest vtables. The original packfile remains unchanged.


`DecodeOriginalMopp()` now also records the deterministic
`hkpMoppBvTreeShape` finish result derived from the verified five-object graph:
the exact shape/code identities, VMX128-aligned source/destination offsets
relative to `__data__`, the copied 16-byte vector, the two endian-decoded
code words at +32/+36, the source refcount constant 1, shape tag 11 and
secondary-member offset 48.

No guest vtable value, guest pointer or PPC callback is emitted. The original
packfile remains byte-for-byte unchanged; this sidecar records the derived
state separately. MOPP instructions are still opaque bytes and are not
executed. This does not instantiate a host `hkpMoppBvTreeShape` or activate a
native solver.


A native C++ corpus replay used the nested resource IDs and complete owner
bodies. It ran `Inspect()`, `DecodeFixups()` and `DecodeTypeReferences()`
for every packfile, and also ran the source-specific `DecodeOriginalMopp()`
on every `HavokMopps` entry.

| Measure | Verified |
|---|---:|
| Packfiles | 7,888 / 7,888 |
| Havoks | 4,970 |
| HavokMopps passing `DecodeOriginalMopp()` | 2,918 / 2,918 |
| Virtual-class references | 69,990 |
| All local/global/virtual fixup edges | 193,286 |
| Typed object identities | 69,990 |
| Exact class names | 18 |
| Bounded MOPP instruction bytes extracted | 10,744,320 |

GCC 14.2, Clang 17 and GCC ASan/UBSan produced identical counts and class
histograms. MOPP instruction bytes were extracted only as bounded opaque data;
they were not executed. This verifies serialized graph structure, not solver
behavior or a playable destruction system.

## Original Havok finish metadata boundary — 2026-12-29

The exact name/signature table now carries the checkpoint #226 finish
classification beside each typed serialized identity. Fourteen entries have
verified simple finish metadata (shape tag, optional secondary-member offset,
and the ragdoll finish-byte contract); four remain explicitly complex and
pending: `hkpCylinderShape`, `hkpMoppBvTreeShape`, `hkpRigidBody`, and
`hkpStorageExtendedMeshShape`.

`NativeHavokObjectIdentity::original_finish` is a pointer to immutable
catalog metadata. It is not a function pointer and does not write guest
vtable constants or mutate serialized bytes. Secondary offsets are stored
without their original guest vtable values. A verified simple finish contract
is still only a description of original guest serialization semantics: no
native C++ `hkp` object, constructor, cleanup, collision agent or solver
instance is created. Complex classes stay pending and must remain gated from
solver use.

Checkpoint #226's full corpus result remains guest-buffer differential
evidence: 7,888 records, 69,990 virtual references, 41,664 simple finishes
and 28,326 unresolved complex finishes. These counts must not be presented
as complete native Havok physics support.

## Native-owned serialized packfile snapshots

`NativeHavokStore` and `NativeHavokPackfileImage` extend the host-memory foundation without pretending to instantiate `hkpRigidBody` or other Havok classes. The store validates the original PC/Xbox360 envelope, all local/global/virtual fixups and the root virtual-class witness using the existing source parser, then copies the unchanged serialized bytes into `NativeHeap`.

The host catalog stores typed objects as `(section, offset, class name)` identities and retains the original fixup graph. Accessors return bounds-checked section-data and object-tail spans. They do not apply relocations into host pointer fields, widen guest pointers, or create C++ vtables. An image shares heap ownership with its store, is move-only, and returns its allocation when destroyed; the arena may then collect empty segments.

The direct Windows build explicitly builds and runs eor_native_havok_heap_test, eor_native_havok_backend_test, eor_native_havok_packfile_image_test and eor_native_havok_scheduler_test. Heap, pool, packfile and clock tests are separate gates; passing them does not establish a physics world. The next required stage is the fixed-provider/root-thread ownership boundary, followed by class-specific native object construction and destruction against exact verified member layouts, shape/body ownership, collision-agent/contact integration and a real solver world. The current serialized graph image is not a solver-compatible Havok object graph.


## Verified serialized class extents

A source-derived catalog records 18 USA Havok 5.1 class signatures and serialized guest extents, including `hkpBoxShape`, `hkpRigidBody`, `hkpMoppCode`, `hkpMoppBvTreeShape` and storage mesh classes. Matching requires both exact class name and endian-correct signature prefix with tag 9 before the name. These are serialized 32-bit guest object extents only, not host `sizeof`, C++ layouts, constructors or solver-ready state. Known objects receive bounded serialized views; unknown signatures remain catalogued but their object view is not exposed.


## Corrected USA worker stack contract — 2026-12-24

The prior CP296 stack addresses were written in the pre-rebase raw-offset space. The retained mapped USA PE has SHA-256
`aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29`;
its executable `.text` raw-to-loaded adjustment is `+0xBA00`. The stack addresses below are corrected loaded VAs, not the old raw aliases.

- `0x824DAE00`: `hkThreadMemory::setStackArea`. Writes size at `+0x30`, sentinel `-1` at `+0x28`, and the source arithmetic for current `+0x20` and end `+0x2C`. It does not write `+0x24`.
- `0x824DAE48`: refcounted per-thread owner publication through `r13+0x104`.
- `0x824DAEB0`: `hkThreadMemory` constructor.
- `0x824DB408` / `0x824DB488`: thread allocation/free chunk entries. The host backend still does not reproduce every provider memory-class contract.
- `0x824DB528` / `0x824DB608`: stack overflow/underflow vtable entries.
- `0x824DB638` / `0x824DB690`: fixed 16-byte worker-stack allocate/free pair. The allocator requests `bytes+16`, returns `raw+16`, and stores magic `0x02345656`, original byte count and memory class in the prefix.
- `0x828F42B8` / `0x828F42E0`: worker owner/profile attach and detach wrappers.
- Worker setup callsites: `0x82977198` constructs the thread owner, `0x829771A4` publishes it, `0x829771C0` allocates the external stack, `0x829771D4` attaches it. Teardown clears the stack at `0x82977484`, frees it at `0x82977490`, and detaches at `0x82977494`.

The thread vtable found at `0x820470EC` has seven entries. Its source aliases for set-stack, cache release, overflow and underflow each require the same `+0xBA00` correction. This also explains why the overflow/underflow routines do not appear in a direct-`bl` caller scan: they are reached through virtual slots.

The native implementation now separates the fixed worker stack header from the generic aligned allocator and models stack current/base/end/previous state with host pointers. It reproduces the corrected `setStackArea` arithmetic, the overflow capacity rule `max(request+1024,4096)`, the saved 64-bit current/base pair, and the literal underflow writes. The PPC underflow does **not** restore `+0x24` or `+0x2C`. A nested-underflow mismatch is rejected rather than freeing an outer segment using the stale child end pointer. This is deliberately fail-closed; it does not claim nested overflow lifecycle closure or worker/job dispatch integration.

The worker's class-1 external stack allocation and class-22 overflow allocation are passed through the host thread allocator API, but `NativeHavokBackend` still lacks the source provider's full memory-class semantics. No real `hkpWorld`, collision/constraint/contact solver or gameplay physics has been established by this stack implementation. The stack regressions validate only the recovered memory transitions and ownership checks.


## Source inline stack API completion

The native thread owner now includes the source allocateStack, shrinkAllocatedStack and deallocateStack wrappers. Requests use the exact Havok 5.1 rule (nbytes + 16) & ~15. In-range allocations advance the current pointer; an overflow call returns the new segment payload. Shrink rewinds current to ptr plus the rounded request. Deallocation rewinds current to ptr before entering underflow when ptr equals the current segment base.

The USA underflow body restores only current (+0x20) and base (+0x28); it leaves end (+0x2C) unchanged. The host implementation therefore marks the stack extent unusable after underflow and rejects further bump allocations until a fresh setStackArea call. This is a deliberate fail-closed guard around the source's stale end field, not an assertion that nested worker-stack lifetimes are complete.


## Root-thread overflow correction — 2026-12-24

The first-initialization branch of USA `0x824DB528` was initially misclassified as a separate memory-provider allocation. Re-reading the call ABI shows it creates a temporary 512-byte message buffer/object, calls `hkError::message` with `MESSAGE_ERROR=3` and ID `0x02BEBA62` because no external stack area was set (source file `\\Memory\\hkThreadMemory.cpp`, line 301), destroys the temporary message object, and then continues through the same class-22 `allocateChunk` path as ordinary stack overflow. It is not a second provider and it does not allocate the overflow segment through a different allocator.

The production implementation now accepts the authentic root-thread initial state (`current=0`, `base=-1`, no external area), allocates the ordinary overflow segment, and allows LIFO allocation/shrink/deallocation within that segment. A dedicated regression covers allocation without `setStackArea`, a second in-segment allocation, shrink, top deallocation and the underflow callback. The host `ErrorReporter` callback ABI now emits the exact type, ID, description, source file and line and its regression checks every field; it is not yet connected to the actual game's native logger/error service.


### Root-thread initial stack error path

The first call to `hkThreadMemory::allocateStack()` with no external area does not switch to a second allocator. USA overflow VA `0x824DB528` formats the recovered error text into a 512-byte `hkErrStream` buffer and calls the `hkError::message` virtual with `MESSAGE_ERROR=3`, ID `0x02BEBA62`, source `\\Memory\\hkThreadMemory.cpp`, line 301. The exact message says a local stack area should be set via `hkThreadMemory::setStackArea()`; after reporting it, the original function continues to allocate a normal class-22 overflow segment through `allocateChunk`. The native stack owner now supports this no-external-area initial state. The host error-report callback is not yet wired, so only the allocation/state transition is covered.


## Direct large-block memory-class route — 2026-12-24

The source API distinction is explicit: cache rows at and below 8192 bytes refill/flush through batch functions with no class parameter; only requests strictly greater than 8192 bytes go through `hkMemory::allocateChunk(size, class)` and the matching `deallocateChunk(ptr, size, class)`. The native thread owner now passes the class only on that direct path. `NativeHavokBackend` records the class alongside requested/usable sizes and rejects a free whose size or class differs. A regression covers 8192 versus 8193 and a class mismatch. This verifies the direct call contract; it does not implement Havok memory-class accounting or multiple class-specific heaps.


### Selector-12 dynamic batch transfer

The original non-empty `0x8253FD40` path now appends source object IDs,
in their original order (including duplicates), to a native-owned
`NativeHavokDynamicJobBatch` bound to the selected task target. It writes the
low 16 bits of the destination index to each object+0x20, advances the two
state counters, clears the source pointer/count and returns the updated job
record through the existing CPU queue. The source selector's one-item fallback
continues to process the resulting count afterwards.

Ownership is read from the high bit of state+0x64; its low 31 bits are array
capacity. For owned data, capacity must cover count, the exact registered
allocation must be mapped at capacity*4 bytes, and a native release callback
must be provided. The stale mapping is removed before that callback runs,
after the address-space lock is released, with the exact capacity*4 size and
memory class 22. Borrowed arrays are not freed. All pointer identities remain
32-bit opaque tokens; no guest address is cast to a host pointer.

The destination is a native host vector, not a guest `hkArray` ABI, native
physics object container or solver. The downstream task owner still needs to
consume these tokens into separately verified native objects and world state.

## Native CPU job queue core

A host-only `NativeHavokJobQueue` reconstructs the generic CPU part of
Havok 5.1 `hkJobQueue`. It uses 128-byte, 16-byte-aligned entries, four
ring-queue slots, active/CPU-waiter/SPU-waiter counters, and source query-rule
order (`CPU: 0,1`; `CPU_BROADPHASE: 1,0`). The ring follows `hkQueue`:
initial capacity 8, doubling on growth, back insertion, front insertion, and
FIFO dequeue from head. USA `addJob` uses back insertion for priority 0
(HIGH) and front insertion for priority 1 (LOW). DO_NOT_POP reinserts the
original record at the front.

The host CPU wait uses a condition variable rather than Xbox semaphores,
guest pointers, or PPC callbacks. Callback adapters carry explicit native
context and a read-only dynamic-data view; they are not implementations of
the title's original callback code.

This is the generic host queue core, not the live game scheduler. The
USA callback targets are no longer wholly unimplemented: bounded native
translations now exist for the recovered JobPop selectors 0, 1, 4, 7, 8, 9,
10, 11, 12 and 13, and for FinishJob completion tags 1..13. The unsupported
JobPop selectors 2, 3, 5 and 6 remain fail-closed. These are adapters over an
explicit caller-owned address space; they are not yet registered by a native
simulation/world owner or driven by a native worker thread.

### USA CPU worker-loop evidence — CP335/CP340

The SHA-pinned mapped-USA audit identifies a separate worker loop at
`0x82530990..0x82530C30` (672 bytes,
`b89660da490b4515d3d11e0b5ad017d2387a1e4dbaf895e51591d75faade19cd`).
It derives the queue from owner + `0x180`, acquires records through
`0x828E7EF8`, obtains the current `hkThreadMemory` owner from the PPC TLS
slot, builds the per-job context through `0x8253DD20`, and dispatches the
16-bit subtype through a 15-entry inline table at `0x82530A4C`. The table
contains branch stubs, not function pointers.

Fourteen subtype values have direct CPU task-body targets: 0, 1, 3..14.
Subtype 2 deliberately has no direct executor in this switch and returns to
the next queue acquisition. The USA function extents and full SHA-256 values,
the 15 table entries, the 14 direct BL targets, and the common completion
helper `0x828E77E0..0x828E7B80` are now pinned by
`ci/audit_usa_havok_worker_dispatch.py`; its regression tests are in
`ci/test_audit_usa_havok_worker_dispatch.py`, and the manual Windows audit
runs against the mapped USA image. The worker switch is distinct from the
JobPop and FinishJob callback tables.

Native code currently includes a bounded `ExecuteBuildAccumulatorJob`
translation used by the subtype-1 task family and a partial
`NativeHavokSolverExportJob` translation for the subtype-10 export path.
These do not complete the full task bodies or their 74 direct callees. The
remaining task handlers, native OS worker entry/exit, worker-pool ownership,
live producer registration, world/solver/agent state, and end-to-end task
completion are not integrated. The exact version-family semantic labels
are crosswalk names, not symbols embedded in the USA image.

The independent worker-memory callback at `0x829770B8` is separately
represented by `NativeHavokWorkerJobMemoryScope`. Its source ordering now
allocates the 32-byte row-3 sidecar before the class-1 worker stack; its
scratch helper reuses only an exact nonzero size, replaces on any other
nonzero size (including shrink), and frees both allocations on zero. The
memory tests cover shrink, growth, zero-release and reacquire. This callback
has not been proven to be the OS thread entrypoint for the `0x82530990`
worker loop; do not connect them without the dynamic owner/dispatch proof.

The mapped-image audit is an instruction-identity check, not a native worker
runtime or gameplay test. Compiling the queue, callback adapters, context
builder and memory scope does not certify Havok simulation or gameplay physics.


### Job-pop callback mutability correction

The public 5.1 `hkJobQueue::JobPopFunc` takes `JobQueueEntry& jobIn`, not a const reference. Its `DO_NOT_POP_QUEUE_ENTRY` result means the callback has modified the input and leaves that modified record on the queue. The native callback signature and requeue implementation now preserve that mutation; a regression test pops the requeued record and verifies the changed payload.
