# Hulk: direct XEXRecomp Windows port (primary migration target)

Uses TGP482's pinned MIT SDK f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e, not a second
PM4 renderer or a copy of the game. This is now the primary Windows migration
path in the existing repository. The single manual Actions workflow defaults
to its private compile-QA target; the previous ReXGlue/NativeXRenderer build is
renamed as a legacy rollback target. This CMake path does not call
`rexglue_setup_target` and does not link ReXGlue. The upstream runtime provides
first-launch game-code compilation, D3D11, D3D12, Vulkan, XAudio2 and kernel API
services, but those facilities are not automatically equivalent to Hulk's
original EoR engine behavior.

The initial 6534 profile uses the established USA EoR device layout and
nine independently matched XDK function signatures. The masked FNV-1a
algorithm is the one in upstream tools/symbols/main.cpp. The pinned mapped
image SHA256 is aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29;
31,053 .pdata functions in executable PE sections, 143 same-length candidates compared, all nine
signatures unique. No XEX, shader bytecode or generated source is committed.

## Windows tool target

From a VS Clang/Ninja environment, with the pinned USA default.xex supplied
privately in assets/:

    cmake --preset release
    cmake --build --preset release --target hulk_xex_scan

This runs the original SDK symbol scanner against the new profile and
requires an exact match to the curated addresses. The certified game target remains deliberately gated: although the core
layout and symbol inventory are present, several required HLE semantics remain
unresolved, including the segmented ring/CPU completion ABI. Even filling the
tables does not certify the runtime.

The four existing USA Title Update corrections (water origin, trajectory,
exit and ledge-region rejection) have equivalent XEXRecomp instruction
hooks in config/game.toml and src/game/tu1_hooks.cpp. They are not an EU
package applied to USA. The hooks still require actual codegen, Windows and
gameplay verification; legacy-path patches remain available until the direct
runtime passes acceptance.

## Additional source validation

The shader and declaration fields use the original USA extractors and the
existing EoR decoder, rather than another XDK version's offsets.
SHA256 of mapped PPC ranges (end exclusive):
- 82876EA0..82876F48: 11109e61c3acdea772c42b6bb6ef50e3a26df9d6e4222160a284dfe13867ad41
- 82871188..828711C8: 8fbb385e67b8717edc39f3ce8760d2b089874c8391361b2808c5dc298ebcfa39

The portable arithmetic regression in tests/test_tu1_semantics.cpp passed
GCC and Clang (ASan/UBSan), 300000 arithmetic checks, 75 region cases and
7 edge checks per compiler. This tests the helper semantics, not guest
instruction dispatch or an actual game session.

    g++ -std=c++20 -O2 -Wall -Wextra -Werror tests/test_tu1_semantics.cpp -o tu1-test
    ./tu1-test

Unknown register bank 2080, remaining shader metadata, stream layout and
completion ABI are not filled with guesses. The runtime gate remains closed.

## 6534 predication: native API replacement

Nine more original XDK bodies were identified by their ABI and unique
masked signatures: BeginVertices, DrawVerticesUP, DrawIndexedVerticesUP,
SetPredication, SetViewport, MakeSpace, WaitForGpu, Query_Issue and
Query_GetData. There are now 18 curated signatures. Naming a body does
not assert that the upstream generic HLE matches every side effect.

The direct TGP482 runtime's SetPredication originally called the guest
body (which emits PM4). The pinned SDK patch now implements the exact
6534 CPU shadow transaction and updates the actual native tile selection
under the renderer lock. The header and diff test are in this directory.
GCC and Clang each matched 50,000 cases against the USA mapped PPC
instructions, including exact order of all shadow stores. The command
ring packet and cursor update are intentionally not executed by this HLE.
The original active NativePC release is untouched.

    g++ -std=c++20 -O2 -Wall -Wextra -Werror -shared -fPIC tests/predication_bridge.cpp -o predication.so
    python tests/predication_diff.py /private/mapped.pe ./predication.so

Eight additional layout entries are verified by original source:
stream stride, six tiling fields, query type. The original USA 6534 `D3DDevice_EndTiling` and `D3D_MakeSpace` bodies are
kept active through source-anchored `GUEST_ORIG` dispatch wrappers instead
of the generic HLE implementations.

EndTiling's original PPC call edges were decoded from the USA image:

- `0x8288AE80` -> `D3DDevice_SetPredication` (`0x8288A788`);
- `0x8288AEF8` and `0x8288AF28` -> `D3DDevice_Resolve` (`0x828897F8`);
- `0x8288AF4C` and `0x8288AFEC` -> `D3DDevice_SetPredication`;
- `0x8288B224` -> `D3DDevice_SetViewport` (`0x8287F188`).

The source guard checks those exact profile symbol values. In the pinned
SDK, `D3DDevice_Resolve` constructs a `ResolveCall` and calls `ResolveTo`,
which reads the guest render state and queues `Backend()->Resolve`. The
title's `SetPredication` wrapper calls the original PPC routine first and
then updates `g_tiling.select`, which feeds `ReadRegisters` / `DrawTiles`.
`SetViewport` remains original guest PPC; the draw path imports its
resulting device register shadow through `ReadDevice` / `ReadRegisters`.
This establishes the intended host mapping for the per-tile resolves and
state changes at source level. It is not a claim that raw guest PM4 ring
packets are consumed by the host renderer.

`D3D_MakeSpace` now runs the original segmented allocation/state-update
body instead of the generic 64-KiB scratch-ring reset. The wrapper flushes
pending BeginVertices work before entering the PPC body, enables the
original CPU-fence mode, and schedules its writeback after the guest
allocator has returned.

The source guard verifies the title symbol addresses, Resolve-to-ResolveTo
mapping, predication-to-host-selection mapping, viewport register path,
and the two original PPC dispatch wrappers.

This remains source-level integration, not a certified Windows runtime.
The original MakeSpace path still depends on guest memory/allocation and
kernel exports; physical PM4 ring consumption is not implemented. Type-9
still lacks the real tiled GPU query-page producer/readback, endian/cache
visibility and query lifetime. The native GPU fence bridge is source-wired
to D3D11 event, D3D12 fence and Vulkan timeline waits but has not run on
Windows or hardware. In CPU-fence mode the patched `WaitForGpu` deliberately
falls back to original PPC after draining the native queue; the watchdog
shortcut is denied unless the guest CPU-fence bit is proven clear, preserving
its requested-ticket comparison and original timeout/recovery. The full game target remains gated.

## Complete required layout key set (not full runtime certification)

All 49 keys in the current core/tiling profile gate are now supplied.
Eight new fields follow the original USA loop constant routines and
shader linker. The ninth, Device_Reg2080, is a logical bank base with
native window offset synthesized as zero, preserving the proven scissor
shadow fields; this is a full-surface model derived from the original
tile transform and upstream SelectedTiles, not a claim that the guest
keeps a usable window offset at +28C0.

The private source audit validates 2,597 PS and 2,597 VS containers against
the original metadata boundaries and hashes of six PPC ranges. 29 VS have
a different auxiliary +0x20 count from the active +0x14 bit field. Do not
set VertexInfo_OutputCount for this profile: the original 6534 linker
828A0D38 / 828A0E60 uses the +0x14 count. The archive check does not
compile or execute any shaders.

    python tools/audit_shader_layout.py /private/mapped.pe /private/SHADEREF.ARC

New independent codegen target (does not need HULK_XEX_BUILD_GAME):

    cmake --build --preset release --target hulk_xex_codegen

The target invokes the actual pinned upstream compiler after its symbol
scan and input hash check. The Windows codegen target has not been run
here. The full game target is still gated on HLE ABI, completion, query,
tiling and gameplay validation. Existing NativePC release is unaffected.

## Indexed user-pointer draw ABI correction

The former 8288D950 DrawIndexedVerticesUP signature was mislabeled.
The original body allocates vertex/index rooms, writes two output pointers
and returns HRESULT; 8288DE90 calls it and performs both data copies.
Both functions have unique masked hashes in the 31,053 mapped PE pdata
entries (40 and 332 instructions respectively).

The HLE now copies only vertex count * stride from source + minimum *
stride and passes signed -minimum as base vertex; the Begin form allocates
independently of the signed base. Index size is format bit 2, endian bits
0..1, as in the original packet setup. Native room failure no longer
publishes a null pointer as a successful allocation. The existing backend
copies exact index lengths, not console dword padding.

A portable regression tested 100,000 plans, 200,000 address identities and
nine invalid cases with GCC and Clang, ASan/UBSan, no AVX/AVX2. This does
not certify actual DX11/DX12/Vulkan rendering.

    g++ -std=c++20 -O2 -Wall -Wextra -Werror tests/indexed_up_test.cpp -o indexed-up-test
    ./indexed-up-test

PPC ranges SHA256: 8288DE90..8288DF30
7058dafed450567a227988bac17b20537559041f163a0d37b5f51911024d05f7;
8288D950..8288DE80
5f144e76e033877a42fcaa19ea6ea1fc28f362ab8064826b5edb2b8563722fb6.

## Native event query (type 8)

USA PPC identifies the startup render barrier at 8263B468..8263B4A4:
CreateQuery(8), Issue(1), GetData(size=4,flags=1), wait while S_FALSE,
then Release. The VM-facing tail wrapper 8263D140 and vtable references
are also present; this is not proof that all query calls use type 8.

Type 8 is now routed to a host GPU completion job. The DX11 event,
DX12 queue fence and Vulkan timeline semaphore confirm work before
publication; no fake CPU fence or occlusion sample is used. Results
are tied to a generation, and the original Release clears only that
generation after the real reference count reaches zero. A five-second
host wait limit, invalid output rejection, and explicit DEVICELOST
on failed completion are new host safety decisions, not claims of
bit-exact original failure semantics. Open DX12 occlusion scopes
are rejected instead of submitting an invalid command list.
## USA XDK 6534 command-ring object layout (offset-only)

The original USA PPC initializes and snapshots the command-ring fields; this
is not an imported 7978 layout. `D3D_MakeSpace` at 0x82886428 calls the
segment helpers at 0x828854A8, 0x82885A40 and 0x828862A0. The original init
path stores the backing base/segment fields at 0x82886C44 and 0x82886C54,
and its current-segment start at 0x82886C50. The snapshot/restore pair
0x82884AA0 / 0x82884AD8 moves the main ring pointers and segment state
between the device object and the saved state block.

The profile now explicitly records:

- `+0x30/+0x34/+0x38`: write pointer, segment end and ring limit;
- `+0x3A38/+0x3A40/+0x3A50`: backing base, segment size and segment start;
- `+0x3A54/+0x3A58`: the auxiliary segment reservation cursor and its limit.

`+0x3A54` is a cursor measured in DWORDs: helper 0x828854A8 performs
`cursor += count << 2`, then compares it with `+0x3A58`, whose initial value
is the backing-area byte size divided by four. Thus each requested unit
consumes four DWORDs (16 bytes); for the `count=4` call in `D3D_MakeSpace`,
the cursor advances by 16 DWORDs (64 bytes). The separate `+0x3A40` field is
the main ring segment size in bytes (initialized from the ring size / 32).
These are not interchangeable with the main
write/end/limit triplet. Reserved gaps remain unnamed until their precise
semantics are traced. `hulk_6534_gpu_ring_layout.h` is an offset-only
big-endian guest ABI view; production readers must use guest-memory accessors.
The compiler regression and profile gate reject offset drift.

The original guest segmented allocator is retained through the
`D3D_MakeSpace` PPC dispatch wrapper described below; the generic 64-KiB
scratch-ring reset is no longer used for this title path.

The adjacent bytes have distinct roles: `+0x2ABC` is `Device_TilingFlags`
(the original PPC tests its top bit for the tiled path), while `+0x2ABD` is
`Device_GpuFlags`; its `0x02` mask is `Device_GpuFlagCpuFences`. These exact
offsets and mask are now checked by the QA source guard, not inferred from
their proximity.

The wrapper sets CPU-fence mode before entering the original PPC body. The
guest path therefore waits on the previous fence using its own wait helper.
After the guest body returns, the wrapper advances the device fence by two
when `XDK_Device_KickFences == 1` and queues the writeback ticket. The ticket
is an ordered `ThreadedBackend::Run` job; it calls `WaitForEventQuery()` on
the selected native renderer and publishes the big-endian guest fence only
when that physical wait succeeds. A separate private marker signal is then
queued because `ThreadedBackend::PassSignals()` otherwise returns when no
signal pointer has been registered; that marker is runtime storage and is
not the game's writeback. D3D11 uses an event query, D3D12 waits on its native
fence (including the open-query segmentation path), and Vulkan waits on the
timeline semaphore. A timeout/device-lost/unsupported result
sets a sticky failure and does not publish completion; the native watchdog
path then falls back to the original PPC body. No guest return register is
overwritten.

This source path now has a physical-completion gate, but actual Windows/GPU
execution has not yet been validated. It does not certify the kernel
allocation path or guest PM4 packet consumption. The host renderer still does not consume
guest PM4 packets as a hardware ring, and the `WaitForGpu` recovery path
remains uncertified. The game-runtime gate stays closed.

Type 9 extended 16-byte results and type 10 remain unresolved at the
host-runtime boundary. The original CPU-side type-9 reduction is now
reconstructed separately; it is not yet connected to a real host query-page
producer.

## USA type-9 occlusion record reduction (CPU-side only)

The USA D3DQuery_GetData body at 0x82882618 reads the query's backing
record-address field at query+0x1C and iterates the tile count stored at
query+0x94. Each tile record is 0x40 bytes (16 DWORDs). The routine always
computes the first result DWORD and computes the remaining three only when
the supplied output size is at least 16 bytes. The byte-order conversions
remain the responsibility of the guest-memory reader.

src/sdk/hulk_6534_occlusion_record.h now reproduces the four original
32-bit accumulator expressions, including PPC modulo-2^32 wraparound.
The final component is `word[1] + word[0] - word[8] - word[9]`; this
was checked instruction-by-instruction against the loads and arithmetic
at 0x82882748..0x828827E4, not inferred from the layout names.
The profile and scanner gate record and validate both query-field offsets. A standalone test is wired
into the normal QA configure stage and has passed locally with GCC and
Clang, -Wall -Wextra -Werror -pedantic and sanitizers.

This is deliberately not presented as a working GPU query implementation.
The host backend still needs to own and read the original per-tile query
records, preserve their fence and lifetime rules, perform the correct
byte-order conversion/cache visibility, and return the original pending /
completed status. The existing scalar host occlusion result cannot stand in
for the complete 16-byte record; type 9 remains gated from game-runtime use.


Source hashes:
- 82882618..828829C8: 88c3954779691f877f6f8f6636ee1474cd3eb1d234e695a2469778517d63f63f
- 82882390..82882618: a73d4ed40fa14eac2f44c3d65fde0586c7c214b5f1b3413ab0088edf9916cdb5
- 8263B468..8263B4A4: 31f94b7dd96a5b9ac01c86aec2059303a383b728f5e50bc6c8a129aaff2e3472
- 8288AD98..8288B258 (USA EndTiling full PPC body): 123b585c8b1009b5544c014c80fc5c1dbf4e27f6cbc038d9c027a43c3cbfbe98
- 82886428..82886524 (USA MakeSpace full PPC body): b84fc4331563e192a0b7733d833fa594b1c79e5bbc400167eb673abc8b541da6

Portable tests: 100254 ABI/generation/publication scenarios on each of
GCC and Clang, C++20, ASan/UBSan, no AVX/AVX2. The backend patches
are source-anchor checked; they have not been built or run on Windows.

    g++ -std=c++20 -O1 -g -pthread -Wall -Wextra -Werror -mno-avx -mno-avx2 -fsanitize=address,undefined tests/event_test.cpp -o event-test
    ./event-test

## Private Windows compile/link gate

The previous unconditional certification gate prevented even compiling
the game. HULK_XEX_BUILD_QA now allows the real host and game-code DLL
to be built privately after static profile validation and the original
SDK scanner. HULK_XEX_BUILD_GAME remains gated on gameplay certification.
The existing single manual workflow now defaults to `xbox_xexrecomp_qa`.
The old ReXGlue target is available only as `xbox_nativepc_legacy`. The XEX
job stages the authenticated USA XEX privately, builds scanner, recompiler,
codegen, Windows host and generated game DLL in isolated phases, then uploads
an allowlisted compile-QA package and raw diagnostics only to the private
`hulk-cloud` release. No public artifact or public game-derived diagnostic
log is created. This job has not yet passed a Windows run.

    cmake --preset release -DHULK_XEX_BUILD_QA=ON
    cmake --build --preset release --target HulkXexNative HulkXexNative_code

The QA runner needs the existing private USA XEX asset and the existing
private token. It publishes only its compiler log to the private
hulk-cloud release. The QA target is not a playable or certified build. It does not yet prove first-launch compilation on the user's machine, menu/input migration, EoR render-target fidelity, original shader/material correctness, physics timing or stable gameplay.

## Vulkan occlusion query generations and pre-Present submission

The pinned SDK's QueryResult previously returned pending until Present
submitted the command buffer, and skipped failed individual result reads.
Its ring of query slots also permitted resetting a completed slot while
a title query still referenced that slot. The new render-owner ledger
retains each measured value across physical query-slot reuse and requires
every sample to be available before returning success. QueryResult submits
outstanding work via the same Submit(false)/Begin path used elsewhere,
without waiting for Present or publishing guessed data.

Pool exhaustion inside an active draw is explicitly marked incomplete;
it is not handled by an unsafe mid-render-pass submit. This is a known
remaining limitation, as are type-9 extended result ABI, device recovery
and actual Windows/GPU validation.

Portable test: GCC and Clang, C++20, ASan/UBSan, no AVX or AVX2:
100000 slot reuse scenarios and one zero-result cache scenario per compiler.

### Query pool pressure and carry arithmetic

Before a new Draw prepares any state, a busy oldest query slot is
submitted if necessary, then waited for on its actual Vulkan timeline
value. The five-second existing QA timeout bounds this rare pressure
path. No active Draw or its local bindings are interrupted. Device
loss and an unavailable result remain distinct from success. The
threaded renderer's two sample-carry additions now saturate instead
of wrapping at 32 bits. This does not remove upstream's renderer-switch
fallback to kAllSeen, which still needs a separately verified replacement.

The portable regression now mixes ordinary and saturating sample counts,
and checks partial result reads and retry: 100002 scenarios per compiler
(GCC and Clang, ASan/UBSan). Windows integration is not yet tested.

## Host-owned physical fence publication (QA)

In the pinned threaded backend, the normal Signal command previously
published when the CPU render owner processed the command, and PassSignals
could publish even sooner after detaching CPU buffers. Both are removed
from that path. Signal wakes the render owner before Present; Execute
waits on the existing native DX11/DX12/Vulkan completion method and only
then advances the guest word. Failure is sticky and later markers cannot
certify a failed prefix. The title's generic wait checks the failure and
uses the existing NoRenderer error path instead of endless false progress.

Scope: this does NOT remove the original CPU-fence flag, pre-backend
PassFence fallback, segment cursor metadata, or remaining 6534 watchdog
ABI differences. A failed native fence currently ends QA rather than
performing original recovery. A wait per Signal can add overhead and
DX12 open occlusion scopes still need safe handling. No certified release
or gameplay claim is made.

The portable state machine was compiled and run with GCC and Clang,
C++20, ASan/UBSan, no AVX/AVX2: 1,048,576 transitions per compiler,
including ordered failure and prohibition of subsequent publication.
The test is added to the existing manual XEXRecomp QA target.

## Owner runtime QA package

After the real Windows host and game DLL compile/link, the existing manual
xexrecomp_qa target builds and uploads a private Hulk-XEX-Runtime-QA ZIP
to AD010/hulk-cloud, instead of discarding all usable runtime output.
The host, native backend dependencies and first-launch compiler follow
the upstream Saints Row release approach. No generated game DLL, XEX,
assets, compiler work or legacy GPU DLL is archived. A SHA256 inventory
records each included file and the exact source commit. The runtime
rejects any other base XEX or external title update before code generation.
See QA-README.txt for the owner's test procedure.

The packager's fixture regression was run locally: allowed members,
manifest hashes, forbidden-file exclusions, duplicate dependency rejection
and missing import-library rejection. It does not prove actual Windows
compilation or successful first-launch compilation/gameplay. The manual
workflow and existing default release target are unchanged.

## Shared USA watchdog and first-fence ownership

The 6534 direct XEXRecomp build now imports the existing EoR
eor_native_gpu_watchdog.h rather than implementing the same PPC routine
again. The original ten authenticated callsites use its checked
stack-state transaction; the native render owner is flushed before
the poll. Inaccessible mappings, unrecognized callsites and real
timeouts retain the original recovery path. The host wrapper checks
Windows page permissions before reading or writing. The previously
generic D3D_WaitForGpu unconditionally returned true, even for the
original disabled-watchdog branch.

PassFence no longer writes a completed guest ticket solely because
the renderer was not initialized. It initializes the selected native
backend and submits through its physical completion queue.

All source patch anchors were checked and reversed to the original
pinned SDK source. The shared watchdog arithmetic was previously
differentially verified; the Windows wrapper itself is not yet
compiled or runtime-tested. The CPU-fence flag, legacy recovery
path and segmented allocator still need independent migration.

## Windows QA failure isolation

Run 392 (48045092267) at 3385a19be582 passed portable helpers, USA
input verification and the official scanner, but failed in the former
combined compile/link command. The detailed ZIP is in the private
release; the public log did not identify the failing C++ target.
Do not claim that this failure is repaired without reading the detailed
diagnostic and passing a new Windows run.

The existing QA target now builds scanner, recompiler, private codegen,
host executable and code DLL in distinct phases, using a two-job cap
for memory pressure. Its raw logs remain private; public output contains
only phase/exit status and bounded compiler diagnostics from hand-written
runtime and tool source paths. A regression rejects generated code and
private symbol details. CMake also derives the partition count from the
same TOML as the recompiler and separates the independent codegen probe
output from the actual game target, avoiding conflicting generated files.

No changes to the existing release target or manual-only trigger.

## Native Vulkan query restart and timeline failure handling

The pinned upstream Vulkan BeginQuery ignored repeated Begin while open,
although the title slot ledger starts a new generation. Restart drops
superseded logical samples and keeps one open slot; the physical pool
retains in-flight samples. DX11 closes the old physical query first.
Vulkan counter reads, waits, command buffer end and submission failures
now prevent premature frame retirement, resource reset, Present or CPU
readback. Device-loss recovery remains the existing render-owner path.
The patched methods were reconstructed for a local C++ mock, passing
1035 scenarios each on GCC and Clang with ASan/UBSan. Configure-time QA
extracts the real five method bodies and compiles the same fixture.
Source anchors and reverse normalization checked against pinned SDK.
No actual Vulkan-driver, Windows runtime or game validation in this pass.
The production EoR target remains unchanged.

## Shared native Documents slot (direct XEXRecomp QA)

The pinned XAM content source (blob 644a9fabb9f5f12a8c3d0173d385df920359f93c) previously used its own
Content/XUID/title/type folder and destructive dispositions. The title-specific
USA type-1 HULK.SAV route now selects the existing EoR Documents/SEGA/The
Incredible Hulk/NativePC/SavedGames slot, uses its verified CRC/length/build
validation and native/legacy metadata decoder, and enumerates just that slot.
Create/open mounts an isolated stage; Close validates the complete original
payload and publishes through the shared durable replacement helper. Existing
progress is not truncated at CreateAlways. The previous committed bytes and
failed stage are retained where possible; header/payload are separate commits,
not a single filesystem transaction. Old direct-runtime packages are refused
when there is no native slot, rather than silently starting a new game.
The upstream narrow host-path VFS is still present: non-round-tripping paths
are rejected. Explicit deletion, separate-process locking, flush callbacks,
legacy direct-runtime migration and HPR mirror refresh are unresolved.
Retail PC saves remain untouched; this is not a PC format converter.
No Windows/game test or actual save/reload has been performed in this pass.

### Native slot transaction regression

The stage now rejects unknown files and directories, symbolic links and
unrelated stage names; cleanup is limited to the known staged file and
empty directory. Existing progress remains untouched on rejection.
Exact local header/test blobs c30b323824c14ec9b4d9d16ff3472f6d5d64216a and
f3ed7df8d7440352ec1aaaca65c3bfff0b701669 passed GCC and Clang C++20,
ASan/UBSan, strict warnings, on actual temporary files on Linux. The tests
cover first publication, replacement and previous backup, invalid save
mutations, intervening snapshot changes, invalid metadata, legacy metadata,
unknown staged files, unrelated stage and symlink rejection and preservation
of a separate retail file. The same fixture is wired to Windows QA; Windows
and real title save lifecycle have not been tested yet.

### Native Vulkan recording admission regression

The six checked Begin call sites from 69c08333c339 now have a configure-time
QA regression that extracts the actual patched method. The fixture is the
same Git blob ef998e1b4e33bd742730220b99221ad874ef132a that passed locally;
the method body FNV-1a32 was 2788fc32 (1455 bytes without the final newline).
GCC and Clang C++20 with ASan/UBSan and strict warnings each reran 4608
scenarios successfully: cached or allocated buffers, allocation failure,
first/second command-buffer begin failure, invalid cursor and prior loss.
The test checks sticky failure, unchanged published recording pair and
no re-entry into the API after failure. This remains a mock Vulkan API
regression, not a physical-device or gameplay test. No release workflow
changes; the active EoR renderer is not modified.

### Vulkan WSI error admission
Pinned upstream oldSwapchain is retired even if vkCreateSwapchainKHR fails
(Vulkan VkSwapchainCreateInfoKHR specification). A replacement failure now
retains the old handle for cleanup only, never re-enters Acquire on it.
Initial creation without oldSwapchain retains bounded window-in-use retry.
Capability, image enumeration, image view, semaphore and idle failures
reject continued execution. Acquire waits at most 100 ms; timeout or
NOT_READY leaves the offscreen submission path available. Unexpected
acquire/present failures retire the renderer generation. Existing owner
cleanup still uses vkDeviceWaitIdle; this does not guarantee bounded
resize/destruction or complete presentation semaphore lifetime proof.

Local GCC and Clang C++20 strict warnings, ASan/UBSan, no AVX: 7168
Acquire scenarios per compiler passed with a mocked Vulkan API.
Fixture Git blob 9e276f9539e2f5d9041fb2ac2d1827d8f5644008 and exact
patched method FNV-1a32 78a27cad (980 bytes without newline).
The fixture extracts the actual method during QA configure. Other
WSI changes checked by pinned source anchor reversal, not executed on
a Vulkan device. No Windows or live Alt+Tab validation, no EoR changes.

### Direct save stage lifetime

The pinned kernel files.cpp and kernel.h now track a single authenticated
Hulk temporary mount with a unique non-XUID device name. Close detaches
its own symbolic link and device, closes open files, and rejects
publication if ownership changed or any recorded write/flush/close/resize
failed. A closed stage cannot be reused by its old handles. The mounted
route admits only the root or HULK.SAV; rename, delete-on-close and
direct deletion of the staged file are deliberately refused until their
USA call sites and recovery semantics are independently certified.
The overall VFS still uses narrow strings and the original serializer
still writes an Xbox-format payload. This is transitional storage.

The four actual method bodies MountNativeSaveStage, CloseNativeSaveStage,
Seek and Resize were compiled with a minimal kernel-state fixture on
GCC and Clang, C++20, strict warnings, ASan/UBSan, no AVX/AVX2. Each
passed 512 real-filesystem scenarios covering mount collisions, stale
identities, resize success/failure, unrelated file preservation and
refusal to publish on altered ownership or latched failure. Local test
blob ccc170ac87caa4884af68854a6b4d46045ded15f, extracted methods
3034 bytes, FNV-1a32 a3ae44b5. QA extracts the same methods during
configure. This is not a full kernel compile, actual title call trace,
concurrent stress test or proof of crash-safe cross-process saving.
The broader path/transfer changes were checked against the pinned
upstream anchors, not exercised with the actual Windows runtime.
