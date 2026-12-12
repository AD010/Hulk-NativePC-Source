# Original PC `hkMemory` allocator — dynamic x86 replay

Status: deterministic Unicorn replay of the **original retail PC x86 instructions**, pinned to the original `HULK.EXE`. This is stronger than static disassembly or a hand-written allocator model, but it is **not a live Windows game-process test**.

## Binary identity

- File: original PC `HULK.EXE`
- SHA-256: `6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233`
- PE: I386 / PE32, image base `0x00400000`

## Executed original constructors

The replay maps the pinned PE and invokes the retail constructors in original ownership order:

1. `hkFixedMemoryBlockServer` constructor `0x667460`, vtable `0x81BA48`, `0x8000` granularity.
2. `hkFreeListMemory` constructor `0x667080`, vtable `0x81B99C`, object size `0xC38`, server at `this+0xA50`.
3. `hkThreadMemory` constructor `0x663A90`, vtable `0x81B450`, object size `0x330`, provider pointer at `+0x10`, cache limit `16`.

The test provides a 16 MiB preallocated backing range at `0x25000000` for the original fixed-block server. That range is a deterministic test arena; its size is **not** being attributed to the retail game or copied from the Xbox XEX.

## Runtime path

TLS is installed and removed through the original helper `0x6640B0`. That function itself executes the retail AddRef/release logic and calls the original PE imports for `TlsGetValue` and `TlsSetValue`; only the Win32 API boundary is supplied by the Unicorn harness. The stack-spill path `0x663FA0` also executes the original code and obtains the current `hkThreadMemory` through the image TLS index at `0x8E5118`.

The allocator tests execute the original `0x663ED0` allocate, `0x663F30` free, `0x664150` aligned allocate, `0x6641A0` aligned free, and `0x663D40` thread-cache flush. The upstream `hkFreeListMemory` methods are native x86 functions in the same image, including batch/single allocation/free and its region allocator.

## Deterministic results

- All 16 `hkThreadMemory` classes tested: `8, 16, 32, 48, 64, 96, 128, 160, 192, 256, 320, 512, 1024, 2048, 4096, 8192` bytes. Three distinct non-null blocks allocated in each class, freed, and reallocated in reverse/LIFO order at the exact same addresses.
- 24 allocations/frees in the 64-byte class: the per-thread free-list count stopped at its configured threshold of `16`; the trim path ran.
- Requests larger than the local `0x2000` threshold (`0x2001`, `0x4000`, `0x10000`) went through the upstream single-allocation/single-free path and reused the returned block.
- Stack spill through `0x663FA0`: `TlsGetValue` called once by that path, a non-null spill allocated with the `0x1000` minimum, and the four original stack-state words restored by `0x664070`.
- Aligned allocate/free for sizes `100`, `257`, `4096`, alignments `16`, `32`, `64`: guard `0x02345656` checked and the same backing allocation reused after free.
- Final thread flush `0x663D40`: 76 cached non-null nodes across 16 nonempty bins drained; 19 actual calls reached `hkFreeListMemory::batchFree`; all 17 per-thread bin counters ended at zero.
- TLS unpublish through `0x6640B0`: original `TlsSetValue` wrote null and the `hkThreadMemory` reference count returned from `2` to `1`.
- Original upstream vfunc hits: 23 batch allocations, 23 batch frees, 6 single allocations, 6 single frees, 37 region allocations and 26 region frees.
- Total: 38,392 original x86 instructions, 321 top-level retail calls. Two independent runs produced byte-identical JSON reports.

## Win32 boundary models / limits

Unicorn models the Win32 imports only: `TryEnterCriticalSection` returns deterministic success; `LeaveCriticalSection` is a no-op with acquisition/release pairing counted; critical-section initialization succeeds; `GetCurrentThreadId` returns a fixed test ID; TLS uses a deterministic per-replay key/value map while the retail call sites and helper remain original machine code.

Consequently, this replay does **not** establish live Windows TLS, real kernel critical-section contention, multiple concurrent threads, OS-backed page acquisition/growth, process shutdown under the game's scheduler, Havok world creation, or gameplay collision. It proves that the original retail x86 allocator code, object layouts, non-null ownership transitions, thread cache, large bypass and TLS helper paths behave consistently under the stated deterministic host boundary.

## Reproduce

Install the pinned offline wheels `unicorn 2.1.4` and `pefile 2024.8.26`, then run:

```powershell
python pc2008_mod/tools/replay_pc_hkmemory_allocator.py --exe "C:\Games\The Incredible Hulk\HULK.EXE" --output hkmemory-native-replay.json
```

The executable SHA is checked before any x86 execution. The script does not patch or write to `HULK.EXE`.
