# Original PC HULK.EXE: hkThreadMemory / hkFreeListMemory reverse engineering

Status: **static reverse engineering is pinned to the original retail PC executable**. This document is about the 32-bit PC executable used by `pc2008_mod`; it is not an Xbox PPC ABI description and it does not claim that the retail game has loaded the staged Xbox physics resources.

## Binary identity and reproducible audit

- File: original retail `HULK.EXE`
- SHA-256: `6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233`
- PE machine: `IMAGE_FILE_MACHINE_I386` (`0x014C`)
- PE image base: `0x00400000`
- The source-path literal `.\\Memory\\hkThreadMemory.cpp` is present in `.rdata`, together with the diagnostic requiring `hkThreadMemory::setStackArea()`.

Run the dependency-free static audit against the user's original game executable:

```powershell
python pc2008_mod/tools/audit_pc_hkmemory.py --exe "C:\\Games\\The Incredible Hulk\\HULK.EXE" --output hkmemory-static-audit.json
```

The audit checks the executable SHA before parsing it, then validates PE32 section mapping, MSVC RTTI complete-object locators, class hierarchy/base offsets, selected vtable entries, constructor byte signatures, the global backend setter, allocator dispatch boundaries, the configured fixed-block size and all 16 `hkThreadMemory` size-class thresholds. It does not patch or write to `HULK.EXE`.

## Identified runtime objects

| Object / role | Evidence | Result |
|---|---|---|
| `hkThreadMemory` vtable | `0x81B450` RTTI + method table | Confirmed |
| `hkThreadMemory` constructor | `0x663A90` | Confirmed |
| `hkFreeListMemory` primary vtable | `0x81B99C` RTTI | Confirmed |
| `hkFreeListMemory` constructor | `0x667080` | Confirmed |
| Global `hkFreeListMemory*` slot | `0x8E5114`, written by `0x6638A0` | Confirmed |
| `hkLargeBlockLimitedMemoryListener` secondary base | vtable `0x81B988`, subobject offset `+0xA18` | Confirmed by RTTI and constructor |
| `hkFixedMemoryBlockServer` vtable | `0x81BA48` RTTI | Confirmed |
| `hkFixedMemoryBlockServer` constructor | `0x667460` | Confirmed |

The `hkFreeListMemory` RTTI hierarchy is:

1. `hkFreeListMemory`, most-derived object at offset `0`.
2. `hkMemory`, primary base at offset `0`.
3. `hkLargeBlockLimitedMemoryListener`, secondary base at offset `0xA18`.

The secondary vtable is `0x81B988`; its constructor writes it at `this + 0xA18`. The primary vtable is `0x81B99C`. This is direct MSVC RTTI evidence, not a naming guess from a debug string alone.

## Bootstrap and ownership chain

The global memory bootstrap is `0x5AABB4`:

1. It obtains the initial aligned memory range through `0x5FEF20`.
2. It allocates a `0x18`-byte `hkFixedMemoryBlockServer` and constructs it with `0x667460`.
3. It allocates a `0xC38`-byte `hkFreeListMemory` and constructs it with `0x667080`, passing the fixed-block server.
4. `hkFreeListMemory` stores that server pointer at `this + 0xA50`; its embedded large-region allocator begins at `this + 0xA54`.
5. It allocates a `0x330`-byte `hkThreadMemory` and constructs it with `0x663A90`, passing the `hkFreeListMemory` provider and cache threshold `16`.
6. `0x6643C0` installs the backend and thread-memory object. `0x6638A0` maintains the global backend pointer at `0x8E5114`; `0x664210` sets the thread-specific value through the Win32 TLS API.
7. The bootstrap obtains the thread's stack area through `0x5A9FF2`, reads the current `hkThreadMemory` using the TLS index at `0x8E5118`, and dispatches its `setStackArea` virtual at vtable slot `+0x08`.

The `hkFreeListMemory` object is `0xC38` bytes; the fixed-block server is `0x18` bytes; the thread-memory object is `0x330` bytes. These object sizes are corroborated by both the allocation arguments in the bootstrap and the constructors/vtables.

## `hkThreadMemory`: per-thread bins, cache and stack spill

### Object fields recovered from constructor and method accesses

| Offset | Recovered role |
|---:|---|
| `+0x00` | `hkThreadMemory` vtable |
| `+0x10` | upstream `hkMemory` provider (`hkFreeListMemory` in the bootstrap) |
| `+0x14` | reference count, initialized to `1` |
| `+0x20` | local stack cursor / current stack position |
| `+0x24` | saved spill-allocation base in the overflow state |
| `+0x28` | saved stack pointer / sentinel state; initialized to `-1` |
| `+0x2C` | local stack limit / end |
| `+0x30` | configured stack-area size |
| `+0x34` | cached-free-node threshold; constructor receives `16` and the provider's `+0x40` policy method returns `false` |
| `+0x38..+0xBF` | 17 `(free-list-head, count)` pairs; class indices `1..16` are used for the 16 size classes |
| `+0xC0..+0x100` | 17 dwords mapping class index to its canonical size |
| `+0x104..+0x303` | byte lookup map for requests through `0x200` |
| `+0x308..+0x327` | dword lookup map for larger classes through `0x2000` |

The constructor initializes the 17 free-list pairs, derives both lookup tables and caps the local size-class path at `0x2000`.

### Exact class thresholds

These are the thresholds decoded from the constructor's x86 compare/branch table at `0x663B00..0x663BF7` and independently checked by the audit script:

`8, 16, 32, 48, 64, 96, 128, 160, 192, 256, 320, 512, 1024, 2048, 4096, 8192` bytes.

`0x663ED0` selects the class for requests at or below `0x2000`. A request above `0x2000` bypasses the local per-thread lists and goes directly to the provider's single-allocation virtual at `+0x0C`. `0x663F30` uses the corresponding single-free virtual at `+0x10` for requests above that boundary.

### Cache batching

- `0x663D70` refills an empty class. When the cache threshold is zero it requests one item through provider slot `+0x0C`; otherwise it asks provider slot `+0x04` for a batch capped at four, returning one item and linking the remainder into the local list.
- `0x663F30` returns a block to the local free list until the cache count reaches the configured threshold.
- `0x663E00` trims an overfull class toward half the threshold, returning blocks in batches capped at four through provider slot `+0x08`. With threshold zero it frees directly through provider slot `+0x10`.
- `0x663D40` flushes the per-thread cached lists. `0x6639A0` drains them to the provider in batches of up to four through slot `+0x08`.
- The `hkFreeListMemory` provider's cache-policy method is vtable slot `+0x40`, function `0x4C9D90`; the implementation is `xor al,al; ret` (false). Consequently, this bootstrap does not disable the `16`-item per-thread cache threshold.

The provider virtuals actually called by these paths are:

| Provider vtable offset | Operation |
|---:|---|
| `+0x04` | batch allocate |
| `+0x08` | batch free |
| `+0x0C` | single allocate |
| `+0x10` | single free |
| `+0x40` | cache-policy query |

### Local stack and overflow spill

- `0x663A50` is `setStackArea(start, size)`. It aligns the start to 16 bytes, stores the adjusted end and resets the spill sentinel.
- `0x663FA0` handles stack overflow. If no stack area is configured, it emits the diagnostic found at `.rdata` offsets `0x41A688` and `0x41A6BE`, including the call-to-`setStackArea()` requirement.
- With a configured stack it reserves a spill allocation of at least `0x1000` bytes and otherwise `requested + 0x400`, adds a 16-byte state header, obtains the active per-thread object using `TlsGetValue` and allocates through `0x663ED0` with tag `0x16`.
- `0x664070` restores the four saved stack-state words from that header and releases the spill through `0x663F30`.
- The aligned allocator pair is `0x664150` / `0x6641A0`. The allocation path places a 16-byte header before the aligned user pointer; the free path checks the guard (`0x02345656`), poisons it (`0xDEADBEEF`) and returns the original raw allocation to `0x663F30`.

## `hkFreeListMemory`: upstream global allocator

The primary vtable at `0x81B99C` exposes, among other entries:

| Vtable offset | Function | Recovered role |
|---:|---:|---|
| `+0x00` | `0x667310` | destructor |
| `+0x04` | `0x6664E0` | batch allocate |
| `+0x08` | `0x666640` | batch free |
| `+0x0C` | `0x666460` | single allocate |
| `+0x10` | `0x6665E0` | single free |
| `+0x40` | `0x4C9D90` | cache-policy query; returns false |

`0x666460` and `0x6665E0` use a separate global small-block path:

- Requests below `0x200` bytes use `hkFreeListMemory`'s own small free-list table at `this + 0xB10`, indexed by a 16-byte size class (`(size + 0x0F) >> 4`).
- Requests at or above `0x200` route to `0x66D000` through the embedded region allocator at `this + 0xA54`.
- `0x66D000` rounds its requested region size with `(size + 0x1F) & ~0x0F` and enforces a minimum of `0x100` bytes before taking the region path.
- The embedded allocator holds the fixed-block server pointer at `hkFreeListMemory + 0xA50`.

The `hkFixedMemoryBlockServer` object is `0x18` bytes. Its constructor at `0x667460` sets `+0x04` to `0x8000` and aligns the supplied range boundaries to 16 bytes. This is the server's configured fixed-block granularity; it is **not** the `hkThreadMemory` class size and must not be called a Windows OS page size without separate evidence.

## Relationship to the Xbox XEX findings

The original Xbox PPC code supplied separately establishes its own 26-MiB arena and 8192-byte page-class lifecycle. The original PC executable independently has `hkThreadMemory` with a largest local class of `0x2000`, plus a global `hkFreeListMemory` and a fixed-block server configured at `0x8000`.

The matching `0x2000` ceiling and the `hkThreadMemory` class name are useful architectural parallels. They do not establish binary-compatible structures, the same provider implementation, the same addresses, or the same allocation ownership rules. The Xbox PPC addresses and arena constants must not be copied into the PC bridge.

The PC bootstrap's cleanup path at `0x5AAD3F` also releases regions with sizes `0x10000` and `0xFA000` through the global backend. This is PC x86 evidence from a separate function/address space; it must not be conflated with the similarly-sized value seen in the Xbox XEX analysis.

## Evidence boundary / outstanding runtime proof

**Statically confirmed from the SHA-pinned retail PE:** class names through RTTI, multiple inheritance and offsets, vtable entries, constructors, bootstrap object sizes, TLS call sites, all 16 `hkThreadMemory` thresholds, the `0x2000` and `0x200` dispatch boundaries, the fixed-block server's `0x8000` setting and the provider virtual calls.

**Not proven by the static audit:** a live non-null allocate/free cycle in the retail process, real `TlsGetValue`/`TlsSetValue` behavior under the game's thread scheduler, concurrent free-list contention, resource-manager residency, Havok world construction or collision behavior. The earlier Advance494 replay only exercised a null-free path and substituted the TLS lookup; it is not a dynamic allocator validation.

The next runtime proof must use the original 32-bit PC process and its actual TLS value: capture the provider and per-thread allocator instances, execute allocate/free with a non-null pointer for several size classes (including a request above `0x2000`), verify the correct owning backend on release, then verify thread-exit cache flush. No bridge code should replace or emulate this allocator until that ownership trace is captured.

## Dynamic original-code replay

The static findings above are now complemented by a reproducible Unicorn replay of
the original retail x86 constructors and allocator methods. See
`docs/PC_HKMEMORY_DYNAMIC_REPLAY.md` and
`tools/replay_pc_hkmemory_allocator.py`.

The replay executes the original `hkFixedMemoryBlockServer`,
`hkFreeListMemory`, and `hkThreadMemory` constructors; performs non-null
allocation/free/reuse across all 16 size classes; exercises the 16-entry local
cache and large-allocation bypass; runs the TLS ownership helper
`0x6640B0`, stack spill/restore, aligned allocation/free and final local-cache
flush. Two runs produced byte-identical reports. The replay uses a deterministic
preallocated test arena and models narrow Win32 TLS/critical-section imports.
It is not a live Windows game-process or concurrency test.
