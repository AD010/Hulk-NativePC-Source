# USA XEXRecomp QA candidate — not the finished NativePC product

This directory contains the pinned TGP482 Xbox360XEXRecomp integration and
Hulk-specific PPC ABI, XDK, renderer-bridge and differential-test work. It is
used by the current manual Windows QA workflow; it is not a zero-Xbox game
runtime.

The single manual workflow
`.github/workflows/hulk-free-windows.yml` downloads and authenticates the
private USA XEX and EoR banks, builds the statically linked
`incredible_hulk.exe` QA candidate, checks its package/import inventory and
publishes the candidate only to the private `AD010/hulk-cloud` release.
It has one job and one visible build progress indicator. The independent
PC2008 bridge remains in `.github/workflows/hulk-pc2008-bridge.yml`.

The candidate is based on XEXRecomp, not ReXGlue. However, it still embeds
and executes translated USA PPC guest code and uses Xbox kernel/XAM/XDK
compatibility services. Its ZIP is a developer QA artifact, not a playable
zero-Xbox NativePC release. It does not certify complete gameplay, the live
EoR Draw-to-Present path, Havok world integration, full input/UI/audio/save
parity, or stable long-session operation.

The current workflow intentionally stops after the private QA candidate
and diagnostic-log publication. It does not build or publish a zero-Xbox
host-validation ZIP: the former trailing packaging steps referenced build
directories that this workflow never configured. Those orphaned steps have
been removed rather than left as a misleading second half of the build.

The final product requirements and canonical original IND/ARC asset policy
are specified in `NATIVEPC-RUNTIME-README.txt`. Original USA game archives
remain user-owned external inputs; do not bundle them or replace the normal
asset path with mandatory HPK conversion.

Everything below this notice is preserved historical implementation/research
material. Statements that describe a guest build, a release ZIP, the
`HulkXexNative` target or the prior ReXGlue/XEX integration are not current
build instructions, product claims or supported release steps.

---

## Historical guest recompiler implementation notes (not current build instructions)


Uses TGP482's pinned MIT SDK `f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e` for
the guest-code/runtime migration. The guest runtime is now linked with the primary EoR Vulkan renderer in `native_port/`.

The existing EoR production game target builds and links
`hulk_eor_native_resources`, `hulk_eor_native_gpu` and the independent
Win32 Vulkan host. Its Windows startup selects `EorInitialize` and exclusive
EoR presentation. That renderer owns original EoR Draw/material/shader/texture
and frame execution work; it is not merely reference code and must remain the
primary renderer in the finished migration.

The current NativePC build configures this module together with the existing `native_port` EoR/Vulkan host. `HulkXexNative` links the guest bridge and EoR host into one PE. Before guest boot, `GameInfo::window` calls `OnNativeWindow`: the host-services table is built and installed, `StartNativeEorHost` creates the native Vulkan device/swapchain and exclusive frame owner, and capture is enabled only after that startup succeeds. The guest HLE calls then enter the versioned source-call bridge. This confirms the boot/renderer handoff in source; it does not prove that a complete live game frame passes the replay admission gate.

The existing single Windows workflow builds the integrated NativePC application from `native_port/recompiler` and `native_port`. `HULK_XEX_BUILD_RUNTIME` enables the single linked runtime; `HULK_XEX_BUILD_CERTIFIED` remains blocked until the USA 6534 ABI and gameplay gates below are actually resolved. The pinned USA 6534 SDK patch inserts `DispatchSourceCall` into the verified D3D HLE wrappers. The guest callback uses the copied XEX register layout and versioned host-services ABI; it does not alias the old ReX PPC context. The host callback is linked through `hulk_xex_eor_bridge` to the existing EoR capture/GPU/Vulkan host. Startup installs the table and starts the exclusive Vulkan host before `kernel::Boot`. The unresolved part is later in the frame path: a captured Draw sequence must still provide complete, source-authenticated geometry, material, texture, render-state, shader and command-timeline evidence before it is admitted to GPU replay and Present.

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
requires an exact match to the curated addresses. The fully certified game target remains deliberately gated: although the core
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

The logical 2080 bank base has a USA-derived shadow mapping, but its hardware
window offset is synthesized by the native full-surface model. Remaining shader
metadata, stream layout and completion ABI are not filled with guesses. The
certified runtime gate remains closed.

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
The direct XEXRecomp HLE has its own shader/runtime changes, but they do not replace or modify the primary EoR renderer. The final migration must keep the EoR Vulkan path as the rendering backend.

    g++ -std=c++20 -O2 -Wall -Wextra -Werror -shared -fPIC tests/predication_bridge.cpp -o predication.so
    python tests/predication_diff.py /private/mapped.pe ./predication.so

Eight additional layout entries are verified by original source:
stream stride, six tiling fields, query type. Important remaining ABI
differences: 6534 EndTiling can return E_OUTOFMEMORY, while the generic
implementation returns zero; GetData writes an extended 16-byte record
when requested; MakeSpace and WaitForGpu carry original segment/recovery
semantics. Do not activate them without resolving those differences.
The game runtime remains gated, not a tested release.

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

New independent codegen target (does not need HULK_XEX_BUILD_CERTIFIED):

    cmake --build --preset release --target hulk_xex_codegen

The target invokes the pinned upstream compiler after its symbol scan and input hash check. The certified game target remains gated on HLE ABI, completion, query, tiling and gameplay validation. The single Windows workflow now uses `native_port/recompiler` as the guest build module and adds the parent `native_port` renderer into the same NativePC executable; there is no separate top-level recompiler game or alternate Vulkan presenter.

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
Type 9 extended 16-byte results and type 10 remain unresolved.

Source hashes:
- 82882618..828829C8: 88c3954779691f877f6f8f6636ee1474cd3eb1d234e695a2469778517d63f63f
- 82882390..82882618: a73d4ed40fa14eac2f44c3d65fde0586c7c214b5f1b3413ab0088edf9916cdb5
- 8263B468..8263B4A4: 31f94b7dd96a5b9ac01c86aec2059303a383b728f5e50bc6c8a129aaff2e3472

Portable tests: 100254 ABI/generation/publication scenarios on each of
GCC and Clang, C++20, ASan/UBSan, no AVX/AVX2. The backend patches
are source-anchor checked; they have not been built or run on Windows.

    g++ -std=c++20 -O1 -g -pthread -Wall -Wextra -Werror -mno-avx -mno-avx2 -fsanitize=address,undefined tests/event_test.cpp -o event-test
    ./event-test

## Integrated NativePC Windows build

The existing `hulk-free-windows.yml` workflow retains its single manual NativePC build target and the separate original-PC ASI bridge target. The NativePC target configures `native_port/recompiler`, adds the parent `native_port` renderer, and produces one `incredible_hulk.exe`. It runs source regressions, validates the pinned USA layout, runs the PPC translator, and links the Windows host and game code into that executable.

    cmake --preset release -DHULK_XEX_BUILD_RUNTIME=ON
    cmake --build --preset release --target HulkXexNative HulkXexNative_code

Actions run [#48820935942](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/48820935942), source commit `be71a0b938f78b3ce3e187ec172e84741d161958`, completed successfully: scanner, PPC recompiler, USA code generation, Windows host, game-code DLL and runtime package all built. The same job separately compiled the production EoR Vulkan libraries and passed their authenticated Lavapipe pixel-readback gate. This is not proof of XEX Draw → EoR Present integration or gameplay; the XEX executable did not link the EoR frame path.

The latest restored `native_port` selection was run as Actions [#48869134736](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/48869134736) on `23779f5`. It failed before checkout/source validation because five GitHub expressions in that job were accidentally escaped, producing an invalid checkout refspec. The expressions were corrected in commit `57beac5834085e4fe4479ec372dc85aa353a41c2` and a regression check was added in `c2bf63f5a048227e4797fcc940acad1126cabd5d`. No post-fix Windows run has yet verified this job.

The compact NativePC runtime ZIP is delivered only to the owner-private `hulk-cloud` release after its inventory and provenance gates. It excludes the original USA XEX and Xbox Data tree; the authenticated USA XEX is a private build-time translation input and its translated guest image is embedded in the EXE. The compact package still expects the matching USA resource root for asset lookups. A successful Windows build or link is not gameplay or rendering certification.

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
value. The five-second native wait bound applies only to this rare pool-pressure path
path. No active Draw or its local bindings are interrupted. Device
loss and an unavailable result remain distinct from success. The
threaded renderer's two sample-carry additions now saturate instead
of wrapping at 32 bits. This does not remove upstream's renderer-switch
fallback to kAllSeen, which still needs a separately verified replacement.

The portable regression now mixes ordinary and saturating sample counts,
and checks partial result reads and retry: 100002 scenarios per compiler
(GCC and Clang, ASan/UBSan). Windows integration is not yet tested.

## Host-owned physical fence publication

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
ABI differences. A failed native fence currently fails the runtime operation rather than
performing original recovery. A wait per Signal can add overhead and
DX12 open occlusion scopes still need safe handling. No certified release
or gameplay claim is made.

The portable state machine was compiled and run with GCC and Clang,
C++20, ASan/UBSan, no AVX/AVX2: 1,048,576 transitions per compiler,
including ordered failure and prohibition of subsequent publication.
The source regression runs as part of the direct XEXRecomp runtime build.

## Owner NativePC runtime package

The single `hulk-free-windows.yml` NativePC job configures this module and the existing `native_port` host, then links the generated USA guest translation and EoR/Vulkan bridge into one `incredible_hulk.exe`. The private USA XEX is authenticated and translated at build time; its normalized guest image is embedded in the executable. It is not an external first-launch compiler and the release ZIP does not contain `default.xex`, XEX loaders or an Xbox `Data/ARC/IND` tree.

The compact ZIP contains the executable, matching TOML, required linked runtime dependencies, license notices and the authenticated EoR banks under `eor_offline/`; the SHA256 manifest records the exact source revision and package inventory. It is delivered only to the owner-private `AD010/hulk-cloud` release. The runtime still expects a separately installed matching USA resource root for original archive lookups; full PC-format replacement of every live asset lookup is not certified. See `NATIVEPC-RUNTIME-README.txt` for the package boundary. A successful compile and ZIP verification do not certify an in-game scene or full frame correctness.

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

## Windows build failure isolation

Run 392 (48045092267) at 3385a19be582 passed portable helpers, USA
input verification and the official scanner, but failed in the former
combined compile/link command. The detailed ZIP is in the private
release; the public log did not identify the failing C++ target.
Do not claim that this failure is repaired without reading the detailed
diagnostic and passing a new Windows run.

The direct runtime build now builds scanner, recompiler, private codegen,
host executable and code DLL in distinct phases, using a two-job cap
for memory pressure. Its raw logs remain private; public output contains
only phase/exit status and bounded compiler diagnostics from hand-written
runtime and tool source paths. A regression rejects generated code and
private symbol details. CMake also derives the partition count from the
same TOML as the recompiler and separates the independent codegen probe
output from the actual game target, avoiding conflicting generated files.

The single Windows workflow builds the integrated `native_port/recompiler` + `native_port` NativePC executable; it does not build a second XEXRecomp-only retail candidate.

## Native Vulkan query restart and timeline failure handling

The pinned upstream Vulkan BeginQuery ignored repeated Begin while open,
although the title slot ledger starts a new generation. Restart drops
superseded logical samples and keeps one open slot; the physical pool
retains in-flight samples. DX11 closes the old physical query first.
Vulkan counter reads, waits, command buffer end and submission failures
now prevent premature frame retirement, resource reset, Present or CPU
readback. Device-loss recovery remains the existing render-owner path.
The patched methods were reconstructed for a local C++ mock, passing
1035 scenarios each on GCC and Clang with ASan/UBSan. Runtime configuration
extracts the real five method bodies and compiles the same fixture.
Source anchors and reverse normalization checked against pinned SDK.
No actual Vulkan-driver, Windows runtime or game validation in this pass.
The production EoR target remains unchanged.

## Shared native Documents slot (direct XEXRecomp runtime)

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
of a separate retail file. The same fixture is wired into the Windows runtime build; Windows
and real title save lifecycle have not been tested yet.

### Native Vulkan recording admission regression

The six checked Begin call sites from 69c08333c339 now have a configure-time
build-time regression that extracts the actual patched method. The fixture is the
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
The fixture extracts the actual method during runtime configuration. Other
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
3034 bytes, FNV-1a32 a3ae44b5. Runtime configuration extracts the same methods during
configure. This is not a full kernel compile, actual title call trace,
concurrent stress test or proof of crash-safe cross-process saving.
The broader path/transfer changes were checked against the pinned
upstream anchors, not exercised with the actual Windows runtime.


## Static guest-code linkage research

The pinned XEXRecomp dispatcher normally resolves generated guest code from a
separate game-code DLL on Windows. For Hulk's native host, a second internal
game-code DLL is not inherently necessary: the generated translation units can
be linked into the CPU-runtime module itself. The new
tools/patch_sdk_static_dispatch.py adds a Windows dispatch::LoadBuiltin()
path that binds the linked PPC mapping/import/body/symbol tables, exact-call
map, image bounds, entry address and optional XDK layout directly. The
upstream dispatch::Load(dll) path remains available for research tools.

This static-dispatch patch is now used by the integrated guest runtime: translated PPC partitions and the builtin mapping are linked into the same `HulkXexNative` PE rather than loaded from a separate game-code DLL. It is an implementation component, not gameplay certification. The unified executable and its package are produced by the existing NativePC Windows builder; successful linking still does not establish that live guest Draw commands generate a complete EoR frame.


## Existing Hulk host bridge contract

The existing `native_port` has a versioned C ABI for the direct XEX
guest-to-EoR host bridge. The pinned USA 6534 SDK patch inserts
`DispatchSourceCall` into Draw/target/depth/Clear/Resolve/tiling/EndVertices/
Swap HLE wrappers. The host-side callback copies the XEX register snapshot
through `XexPpcContextView`; it never aliases ReX's `PPCContext`.
The XEX physical-memory read route now uses the pinned runtime's
`VirtualFromPhysical` alias: physical RAM at guest VA `0xA0000000`,
not ReXGlue's base-plus-4-GiB alias. The ReX path retains its existing
mapping.

The Win32 boot and link boundary is now integrated: `OnNativeWindow` builds/installs the host-services table; `StartNativeEorHost` creates the existing NativePort Vulkan device, swapchain and exclusive frame owner; the bridge enables capture only after that setup succeeds and before the USA guest boots. `hulk_xex_eor_bridge` is linked with the EoR GPU/Win32 host libraries in the one executable. The capture source no longer needs a ReX PPC-context alias for the direct guest path.

The remaining blocker is frame ownership, not the existence of the bridge: `TryWorkerEorFrame` accepts only an immutable source frame whose Draw snapshots and command timeline are complete. Its automatic owner-catalog factory must resolve original USA model, material, texture, shader/effect, render-target and pass ownership from authenticated sources on the same Vulkan device; exact SPIR-V/PSO identity and the real guest Present must then pass the worker admission path. A missing Draw snapshot, dropped mailbox epoch, unresolved owner or incomplete pass returns `kNotReady` and leaves the fallback presenter untouched. The source contains this strict path, but no independent in-game frame/Present or complete visual parity has yet been verified. Additional original XDK device-shadow, query/fence and nested guest-call semantics also remain subject to direct-runtime verification.
