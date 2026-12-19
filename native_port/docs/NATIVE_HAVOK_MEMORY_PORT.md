# Native x64 Havok memory foundation

## Scope

This is a new host-native Windows x64 memory subsystem for the eventual native Havok/game runtime. It returns real 64-bit host pointers and obtains segment memory from VirtualAlloc/VirtualFree on Windows. A POSIX page provider exists only to run the same C++ regression suite under GCC and Clang.

It is not a guest heap and does not reinterpret PPC addresses as Windows pointers. It also does not claim to be a complete Havok allocator or live-game physics integration. The original guest heap uses a 32-bit segregated size-bin tree, pressure/provider callbacks, TLS caches and additional growth/reclamation paths. This first host implementation uses an intrusive size-ordered treap; it preserves recovered allocation invariants, not original internal node layout, bin traversal order or byte-level behavior.

## Reverse-engineering basis

Private checkpoint CP241 in hulk-cloud recovered the original USA Havok 5.1 general heap and page backend from the pinned mapped image. The audited functions include:

- 0x828F08A8: general heap construction.
- 0x828EFD18 and 0x828EFC78: allocation entry and helper.
- 0x828EF358, 0x828EF5E8, 0x828EF6F8 and 0x828EF808: size-tree indexing, insertion, unlink and best-fit traversal.
- 0x828F0388 and 0x828F0470: free/coalescing and usable-size query.
- 0x828F00F8 and 0x828EF550: terminal collection and reset.

The checkpoint's differential suites ran 144 scenarios under GCC and Clang, including 14,740 client allocation/free pairs and 7,717,269 original PPC instructions. Those comparisons covered the recovered guest heap/page metadata and returned guest addresses. They did not validate a Windows x64 heap ABI and did not implement every OS provider/pressure/TLS behavior.

## Native implementation

NativeHeap currently provides 16-byte alignment, a 256-byte minimum chunk, native size_t overflow checks, real host pointers, OS-backed segments, a terminal top chunk, intrusive size-ordered free-block tree, boundary tags, adjacent free-block coalescing, best-fit reuse, empty-segment collection without relocating live allocations, thread-safe public methods and rejection of foreign/interior/already-freed pointers.

The block header is a new x64 structure. No field offsets are shared with the original 32-bit Havok heap.

## Validation

ci/eor_native_havok_heap_test.cpp covers basic allocation/reuse, boundary-tag merging, invalid and overflow pointers, collection of a fully free segment while another segment still owns a live object, deterministic fragmentation, payload integrity and concurrent allocate/free calls.

Locally checked in this work session with GCC and Clang using C++23, warnings-as-errors, AddressSanitizer and UndefinedBehaviorSanitizer. This is host-side Linux validation of the same allocator source. A Windows/MSVC or clang-cl build is still required.

## Not yet implemented

- Exact original size-bin tree/bitmap and guest allocation order.
- Original page-provider vtable and its OS allocation/protection semantics.
- Memory-pressure listeners, in-place growth/shrink and complete collection/statistics paths.
- Original thread initialization, OS TLS binding and thread-local allocation caches.
- Native Havok object reference lifecycle, collision agents, constraints, contacts, island updates and solver integration.
- Binding this native heap to a fully native Havok/world implementation and removing all guest PPC/XDK dependencies from the final game runtime.

This is a verified memory foundation only, not a claim that Havok, complete game logic or the final native Windows game has been completed.


## Native-owned serialized packfile snapshots

`NativeHavokStore` and `NativeHavokPackfileImage` extend the host-memory foundation without pretending to instantiate `hkpRigidBody` or other Havok classes. The store validates the original PC/Xbox360 envelope, all local/global/virtual fixups and the root virtual-class witness using the existing source parser, then copies the unchanged serialized bytes into `NativeHeap`.

The host catalog stores typed objects as `(section, offset, class name)` identities and retains the original fixup graph. Accessors return bounds-checked section-data and object-tail spans. They do not apply relocations into host pointer fields, widen guest pointers, or create C++ vtables. An image shares heap ownership with its store, is move-only, and returns its allocation when destroyed; the arena may then collect empty segments.

The direct Windows build registers and explicitly builds/runs `eor_native_havok_heap_test` and `eor_native_havok_packfile_image_test`. These are resource ownership tests only. The next required stage is class-specific native object construction and destruction against exact verified member layouts, followed by native shape/body ownership and then a real collision/solver world. The current graph image is not a solver-compatible Havok object graph.


## Verified serialized class extents

A source-derived catalog records 18 USA Havok 5.1 class signatures and serialized guest extents, including `hkpBoxShape`, `hkpRigidBody`, `hkpMoppCode`, `hkpMoppBvTreeShape` and storage mesh classes. Matching requires both exact class name and endian-correct signature prefix with tag 9 before the name. These are serialized 32-bit guest object extents only, not host `sizeof`, C++ layouts, constructors or solver-ready state. Known objects receive bounded serialized views; unknown signatures remain catalogued but their object view is not exposed.
