# USA native surface and GPU completion migration

Source input: USA default.xex SHA-256
`346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0`.
Mapped PE image base 0x82000000. The addresses below refer to the
mapped image, not raw PE file offsets or historical recomp addresses.

## Original surface object

| Original PPC range (end exclusive) | SHA-256 of mapped instructions | Observed contract |
|---|---|---|
| 8287F228–8287F2C0 | 715508b73881b69ac87f24bd70d4169d4f4d6e8c32ef1a5ecf465e903b61e70d | object+24; sample selector bits 16..17; device+10368 |
| 8287F2C0–8287F624 | c7ef7ebb7814c1ef8c487fde65a5a7665fd636800973f045aa1c04699aebd842 | SetRenderTarget stores object at device+12440+4*slot; object+28 supplies color encoding |
| 8287F628–8287F79C | a6a9ad77526a00ca28d78ae4ace351225fc47d45c503a12e2566fd85512c9284 | SetDepthStencilSurface stores device+12456; object+28 supplies depth encoding |

`eor_original_surface_object.h` decodes logical size, sample count and
format from the object. The resulting description retains no physical
tile address. The production snapshot and native target planner now use
this evidence, cross-checked against the original device state. This
does not yet eliminate the historical backing-equivalence witness in
`PlanOriginalNativeTargets`. Distinct original objects can refer to the
same previous image contents. Replacing that witness requires proving the
engine-level ownership transition, not assuming identical dimensions
imply identical content.

## Original synchronization

| Original PPC range (end exclusive) | SHA-256 of mapped instructions | Observed contract |
|---|---|---|
| 82885BC0–82885C00 | 9bf019ba0ce2d89e5d23b342e43759a755c0f87c2a0a570419398bf67af65bd8 | compare requested 32-bit ticket against issued and writeback values; current ticket is pending |
| 82885C00–82885CC4 | 8c7682146c4d7626116da5c44705e7bf82d7a7f57aae047efd9f0ae63fdacac6 | blocking wait for nonzero ticket; may kick before polling/waiting |
| 82886530–82886590 | 97320e3bb15ea5374547a2c27710c740e748a119d1f888049d6ab2e71723a063 | kick if needed; test unsigned outstanding count greater than two |
| 82886590–828865C4 | 55c4bd651f053bad35b05a6e5095f6b84fe93119b13332690ca58cd6e555eb6d | copy issued to device+10928, kick, return old issued ticket |
| 828862A0–82886424 | d54ddfb47b563cc76dab21ce6ef6e77c7305a1d20b7e7814c7a6a6510cefb6eb | original segment commit/alignment and new segment allocation |
| 82886428–82886524 | b84fc4331563e192a0b7733d833fa594b1c79e5bbc400167eb673abc8b541da6 | original kick, including wait on issued-2 at 828864F8 |

At 82885C00, the source obtains the completion word through device+10896
and issued ticket through device+10908. The pending comparison uses
unsigned 32-bit differences relative to the current issued ticket.
The original direct BL callers of 82885C00 in mapped .text are:
82880C90, 8288613C, 828864F8, 82886830, 8288BB18, 8288BB64,
8288BB94, 8288BBC0, 8288BC24, 8288BCD4, 82890FBC, 828919B4.
Indirect/tail callers are not included in this count.

The production native frame executor now uses a fixed three-entry
`NativeGpuCompletionQueue` for host-owned transient resources.
Only native Diligent fence observations or a real idle barrier retire
submitted resources. Original Present sequence is metadata only.
The legacy GPU service still supplies ring writeback and interrupts.
A frame-level fence cannot replace all the above waits yet: some
occur during command segment allocation before Present, and waiting
for an unsubmitted frame would deadlock. The remaining native adapter
must establish a segment-level ownership and completion contract
before replacing those original call paths. No fake success/writeback
is authorized by this document.

## Native segment checkpoints and independent content epochs

USA source fence issue 82885958–82885A40 (end exclusive), mapped
instruction SHA-256:
`87f3f1d12320205e6360d605f65c9f9e72329381db5407f82a838b10684dd241`.

At 82885990 the source loads device+10908. At 8288599C and
828859A4 it retains the original segment counter and cursor in
device+13244 and device+13240. The source builds the two completion
writes at 828859CC–82885A04. Under its explicit special condition,
82885A28 and 82885A30 also perform CPU stores. At 82885A34–82885A38
it advances the issued counter by two, including modular wraparound.
This is not the same event as consuming the ring read pointer.

The native path now captures only standalone, unchanged source
command prefixes with a verified +2 ticket transition. An issue during
an active Draw/Clear/Resolve/Present capture scope is not an exact
prefix witness and is deliberately excluded. The optional generated
wrapper requires the pinned USA XEX and unique translated body.

The Vulkan replay forwards prefix progress only after successful
recording. Deferred terminal Resolve is held until the physical
ResolveScene succeeds, and Present until Composite succeeds. The
executor uses a separate real CPU-waitable Diligent fence. Source
ticket labels are coalesced into one signal per actual submission.
Intermediate submission is restricted to a completed native Resolve
boundary; no wait on the current frame is issued by the source hook.
The pinned Diligent DeviceContext.h documents that EnqueueSignal does
not itself flush and that Flush resets PSO and resource bindings.
The current native DrawIndexed path explicitly sets its PSO and
commits shader resources on each draw.

A completed source-labelled native prefix is NOT a proof that all
original GPU-side memory side effects, ring-consumption state or IRQ
callbacks have occurred. The native ledger is not used to manufacture
guest writeback. The original pre-Present blocking calls still need
lossless streaming of the verified operations and a real callback
ownership contract. The current completed-frame mailbox is not a
lossless segment stream.

The independent surface path recognizes frames in which all bound
attachments are fully cleared before first consumption in each
binding lifetime, and texture reads do not reference those attachment
identities directly. The planner bypasses legacy content handoff
inference in this case. Replay-local epochs also ignore pitch and
backing placement for these proven independent lifetimes. A frame
that actually inherits previous image contents across distinct
original wrappers must still retain the transitional import proof.

Portable tests of exact committed C++ headers:
- 200,000 segment ledger transitions with independent reference.
- 250,000 independent logical attachment lifetime transitions.
Both passed clang++ C++20 with ASan/UBSan; full Win32 integration
and GPU execution were not tested in the local container.

## Open scene integration checkpoint — 2026-12-07

Production code through 6301a1c28f7d7d25e2f8bf5b6ef42056dc11e8b7:
the existing Windows EorNativeFrameExecutor can opt into the actual
Diligent scene PrepareOpen/extension/SealOpen route using
HULK_EOR_SEGMENTED_REPLAY=1. It plans two source-proven independent
image sets from the already authenticated complete frame and advances
them at recorded command boundaries. It retains the ordinary complete
material/PSO admission and GPU owner fence. Unsupported schedules leave
the ordinary path unchanged before BeginScene; a failed open recording
is not retried after GPU side effects. A successful actual composite
logs HULK/EOR-OPEN-REPLAY with source_complete=true.

The existing Windows original target graph regression now checks the
schedule and exact storage seal. The existing Vulkan pixel-test scene
phase includes a real readback fixture retaining a prior intermediate
image across a rejected and then accepted extension and checking every
pixel of both the old and final image. These new tests have NOT yet been
compiled or executed in this session. The sole manual Release workflow
was not changed or dispatched; no new binary is available.

This is not live FIFO submission before source Present. The original
independent screen/front identity still requires source authentication
before capture, and AutomaticEorOwner::Prepare still consumes the
complete material/projection/target contract. The private existing
Hulk-XDK6534-Evidence-42413651797 artifact (ID 13592665148, USA XEX
SHA-256 as above) supplies only a limited instruction prefix/caller
inventory, not the complete Present producer or its upstream object
ownership. Do not infer a rotating front buffer from the preceding frame.
Do not remove console wait/writeback/IRQ service based on the opt-in
replay mode or call recording a completed frame live source streaming.

## Resolve destination ABI and short FIFO batches — 2026-12-07

Reused the private checkpoint-04 mapped USA image, SHA256
aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
No new game extraction or public original bytes. The actual Resolve
destination decode at 828898B0..82889928 (exclusive), region SHA256
1782a992ad3f13c16d3b88f2e7570fb8d85ea3149468c376565a82009c4a2984,
reads the r6 texture object: format at +32, size at +36, border at
+40, dimension at +48. For ordinary unbordered 2D the two 13-bit
size fields are minus one and the format is the low six bits.
Unsupported border/volume encodings are not inferred. This proof is
now captured at the actual depth Resolve and consumed by native
allocation planning, with subsequent sampled descriptors independently
cross-checked when present. Multiple copies to the same destination
must retain the same extent and depth encoding. Missing metadata still
requires the existing proof; no fabricated shadow atlas is authorized.

Exact new decoder/test blobs a683cedbe83cffb3d946c98c6057214dc6bf5c67
and d86f0f24067e5425d2768da3fdb66c206db66350. GCC and Clang C++20
strict warnings, no AVX/AVX2, ASan/UBSan pass the same 100000
deterministic descriptor comparisons against the arithmetic transcription
and guarded-read negative cases. Not an instruction-interpreter
differential or GPU readback. New graph and capture integration tests
are wired into existing tests but have not been run here.

Direct Present calls in the mapped .text are 8263B358, 8263CE1C,
82880E28 and 8289E810. At the first, device is loaded from owner+1220
and front from the nested owner+1224 -> +16 -> +24 chain; the same
destination is passed at preceding Resolve 8263B340.
82880E28 instead loads the pointer from device+14828; 8289E810
uses the address device+14844. The second direct call forwards its
argument. These distinct paths rule out a universal early front
pointer inferred from the preceding Present or just device+14828.
The remaining producer ownership and early screen lifetime proof
must be established before a live frame can safely select its front.

Reviewed SaintsRow-XEXRecomp V2 9820fc9dee2c (December 6), current
6e9a61099cd9 (December 7), and Xbox360XEXRecomp 84d59d8e8520.
SDK 49bd10d0cbe6 implements a D3D12 list kick with real fence and
rebind; b517e1e537f2 batches ordinary commands but flushes when
a dependency requires progress. Adapted the latter ordering principle
to Hulk's actual FrameCapture/ExclusiveEorSession: publish a short
completed source prefix at Resolve or Present instead of waiting for
64 commands, and re-arm the bounded drain when FIFO entries remain.
No D3D12 code or other title's device layout imported. SDK
2f0bdc5f886c is a layout change for XDK3529, not USA Hulk XDK6534.
Neither this change nor the donor's multiple graphics APIs proves a
Hulk native GPU completion or performance improvement.

Fixed a previous open-to-sealed storage comparison defect: the full
graph registers the nonallocated terminal destination's extent,
format and sample count. Validate those metadata against the selected
final color and remove only those records before comparing unchanged
physical image storage. Added negative cases and FIFO readiness tests.

Source commits include db9d676, 8d739d2, ab48622, 7eda03b, 427863d,
ae4df11, a62a0b3, 9af2334, 64f058a, bade1c8, 5c3ac9d, f428b35.
Live FIFO GPU Draw still requires incremental projection/material
admission, a genuine early screen owner, and open depth-only graph
support. The existing experimental executor mode still starts from
a complete source frame. No original waits, PM4 writeback or IRQ
ownership removed on incomplete evidence. Manual Release unchanged,
no new Windows binary or real GPU regression result in this pass.

## Incremental Draw preflight and early logical screen — 2026-12-07

Production commit a69fe8d047a721c26d76e6bd28f83f265b73a25d:
the opt-in staged EorNativeFrameExecutor route now preflights its initial
Draw range before BeginScene, and admits the remaining PSO/constant range
only after the preceding Draws actually recorded. The same existing
source material/raster/geometry and Vulkan binding checks run for both
ranges. Absolute frame/ordinal, prepared range and actually recorded
range must agree; a failed continuation aborts and cannot retry Present.
Normal complete-frame preflight remains unchanged by default. The
existing AOT forwarding regression checks the exact same command order
and one Begin/Resolve/Composite, and refusal after the first Draw.
Windows integration not executed in this pass.

Logical source screen recovery in bb04dd29f86b4592bca046567e8c576691f62030:
reused mapped USA image SHA256
aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
The derived renderer constructor 8263ADB0..8263AE38 (exclusive),
SHA256 7f3d4724f29eec44b4cbc69afe9ae035a2d000180eb4dcf889ba8e279aecf823,
assigns vtable 8206B008, zeros +1216/+1220/+1224, and stores this
in singleton 82E78710 at 8263AE0C.
Initialization 8263AF08..8263B05C, SHA256
21fc469c0dd0788e63c1e6c2b3737d30cda8d330b46cd22e6e498207b1fb1dee,
stores r4/r5 width/height at 82E2D990/94 (8263AF34/38),
sets +1216 to 1, and passes +1220 as device-output address.
The +1224 texture is constructed from these same two dimensions
at 8263AFAC and stored at 8263AFC0. The special Present caller
8263B308..8263B35C SHA256
7a50baae2578d0fd08d80f29dfdcf12af74418b5942713719a1aa418d8e823e3
uses owner+1224 -> +16 -> +24 at both Resolve and Present.
That path does NOT establish universal terminal texture ownership.

The live ClearF/Resolve capture now reads the actual engine singleton,
validates vtable, initialization state, and SAME current source device,
and snapshots logical dimensions twice. The explicit capture-derived
prefix planner does not need future terminal dimensions. It rejects
missing or changed observations. The experimental replay uses this
evidence for early allocation when it agrees with the completed source.
No old frame's front pointer or guessed 720p extent is used.
Exact blobs 1b203664e92665d974d23f28d41dc8acedf77cf7 (reader) and
ae68c7ba57107a81e7f56dc040d674346086b922 (test) compiled with GCC and
Clang, strict warnings, ASan/UBSan, no AVX/AVX2: 10000 deterministic
valid observations per compiler plus wrong-device, bad-vtable, mutation,
address-overflow and unreadable-region rejection. The graph integration
fixture uses a separately aligned device identity (8bdd7977), not a
weakened production guard. Actual runtime capture and graph/PSO/Vulkan
integration still need Windows testing.

Outstanding: live prefix owner construction, append-only material and
runtime/font geometry staging, actual command replay from the received
FIFO rather than a completed source timeline, and real guest-ticket
handoff only after native submission. Do not disable original PM4,
writeback, IRQ or Xenos service on the basis of these partial changes.

## 2026-12-07 — independent allocation and watchdog leaf migration

Reused the authenticated private mapped USA image SHA256
aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
The additional original PPC ranges (end exclusive) are:

- 82885B20–82885BC0: 393d4c2c70e11d0b8ce23d9abbb245fbe1b11657c3a5cb6917fce3e15e8c199a.
  The already-completed path returns before watchdog construction. Zero
  is NOT a special case in this API. The pending path retains its owner.
- 8287B230–8287B304: 6c79db9a7b4618666ee129338931eeab70b6eeaf01c82b2accdef67f0528050c.
  Device pointer is watchdog+0, last completion +8, last progress clock
  +12. Flag bit 1 at device+10941 stops the watchdog. It compares the
  original thread clock at [r13+256]+88, completion through device+10896,
  and thread ID at [r13+256]+332 (a distinct TLS read). A completion
  change or owner-thread/reset condition writes the clock; elapsed
  unsigned time >=5000 calls recovery. Only no-mutation returns migrate.
- 828946A0–82894760: 7c4d4f0b97fbe89349cd1571d48b2d84230bc8fec8e4f679dd408021477d1100.
  Calls 82894368 with device+13432 and zero arguments before testing
  that field. On the allowed recovery branch it ORs device+10941 with
  3, stores issued-2 at the completion pointer, clears device+11008,
  and calls 82897648. The alternate path can trap. These are recovery
  effects, NOT authentic native GPU fence observations. Do not
  acknowledge native tickets by copying this forced completion word.

The optional pinned codegen hooks now route the global wait and
read-only watchdog leaves to the exact native C++ helpers. They never
write guest memory, skip a pending wait, or suppress hardware recovery.
The exact helper and test blobs 0097207abecac5bd2a0c876c76c8d7198c6584dd
and c535f9b9ab545e5e7a4bbb196282f170193de1a6 passed GCC and Clang C++20
strict warnings, ASan/UBSan, no AVX/AVX2: 640572 global wait and 5040
watchdog cases per compiler in addition to the existing regressions.

The native graph now omits the physical pitch admission check for
color and depth images only when both independent initialization and
the exact logical resource object are proved, including the depth-only
open path and depth Resolve. Shadow sample/format agreement is still
required; the legacy inherited-content path remains strict. New graph
regressions cover zero pitch, descriptor mismatch and missing descriptor.
No full guest synchronization ownership or game runtime claim is made.

### Authentic writeback command proof

The original issue routine 82885958 constructs ten BE32 words at r4
and returns r4+40. The two writes are cursor then ticket; the physical
address transformation is the low 29 bits plus the E-segment 4096-byte
adjustment, OR 2. The original explicit CPU recovery stores are in
the reverse order and must not be mistaken for host fence completion.
The native observer now confirms all ten words and the return pointer,
in addition to the prior retained-field and +2 chronology witnesses.
Only authenticated metadata crosses the Vulkan boundary. No original
packet execution or physical allocation is required by the native
ledger itself. A missing/overwritten packet removes only writeback
identity, never invents a completion. The two exact helper/test blobs
df7aa96a8ef94fc9d0ba9c9b6809e1b4773545c9 and
b9be36a47d6745a37973520e52a2363715279908 passed GCC and Clang with
ASan/UBSan and no AVX: 338504 new packet mutation/identity cases per
compiler. The PM4 consumer is not yet retired.

The recovery callee 82894368 uses register reader/writer callbacks,
defaults at 82893EC8/82893ED8, reads multiple MMIO indices and emits
diagnostics. 82897648 builds a 256-byte message and calls an optional
global callback at slot+24 with type 84. A native timeout must retain
failure notification and ownership; a synthetic successful writeback
does not replace these operations.

Gate 374 failed before MSVC on three stale menu assertions after the
concurrent Escape pulse change. Updated source checks to require the
new synchronized pulse/reset, modifier guards and queue consumption;
the same actual native input regression must run as well. No failed
source test is disabled.

### Recovery revokes source-completion authority

The mapped USA image and original 828946A0..82894760 region were
re-hashed: aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29
and 7c4d4f0b97fbe89349cd1571d48b2d84230bc8fec8e4f679dd408021477d1100.
The forced issued-2 recovery write must never authorize a source ticket
from a previous queue generation. The new optional hook revokes a
process-lifetime source authority latch BEFORE calling the authentic
recovery body. If the recovery body is missing/ambiguous/occupied,
the optional fence issue hook is not generated. The capture and native
generation check the latch, including prior completed records and new
device/scene generations. Recovery discards source metadata only; the
separate real Vulkan resource-retirement fence remains authoritative.
If recovery races with segment attachment suspension the executor
restores attachments instead of enqueuing a new source label. No guest
writeback is published. A future actual memory writer will additionally
need a mutually exclusive recovery/commit protocol; the atomic latch
alone is not permission to write guest memory.

Exact modified portable source/test blobs
82ff338aed67a40fa7afe271891e091fb304b6ad and
46b09d6256913cfe77b7a99a0699d038b33c711c were compiled and executed
locally with GCC and Clang C++20, strict warnings, ASan/UBSan, no AVX/AVX2:
40000 recovery transitions per compiler, plus the existing 10000 owner
changes, 800000 chronology appends and 200000 ledger transitions.
This is not execution of the Windows hook or a concurrent GPU reset.

Reviewed pinned ElGuslml/rexglue-sdk 4348a344eb86ae456e1ccf7d393085d720cc6ce6,
src/graphics/command_processor.cpp blob a54d6d8f460cc8155e2dc93806c5872e75483f11:
SetSignalGateTagged captures tags on ring write-pointer submission;
PassSignalGate precedes read-pointer, scratch, memory, interrupt, swap
and query signals. It is a void gate, not exclusive ownership transfer
or a suppression hook. The consumer still executes memory writes and IRQ
callbacks. Blocking the gate on a future Present is not valid for the
nested original Kick. Do not install a global blocking gate without a
source-tag-to-segment proof and a cancellable progress path.

Actions 375 returned startup_failure with no jobs, so this additional
candidate has not passed the full Windows source gate. Manual main
workflow and prior verified source revision remain intact.

### Source issue admission and segment-scope chronology

Scanned aligned direct PPC branch instructions across the authenticated mapped USA
image. 82885958 has one direct BL at 828863A8, LR 828863AC, inside 828862A0.
The packet pointer is device+48 cursor plus four bytes (828862B4..BC).
828862A0 is directly called at 828864B8 (Kick) and 828932C4 (alternate segment
commit). Hash of mapped 828862A0..828865C4 range:
903b5c6d08f2b194aeb5cf39dfa05431c9b6f76fd4f651a72a303e8de4f415d8.

Correction to the initial scope hypothesis: prior CompiledSourceCall omitted both
KickSegment and NewSegment, so standalone Kick was NOT counted as a graphics
scope. The actual defect was missing segment concurrency accounting, while
the intentional incomplete-Draw rejection was already correct. The new source
role map includes those two roles only in the EoR source selector, not the
legacy NativeX enum. A single CAS-based stamp tracks graphics depth,
segment depth and activity, so a same-thread standalone segment can
publish while an incomplete Draw or foreign segment cannot. No wrapped
or reused issue epoch is accepted. The caller LR, cursor+4, original
two-write packet and retained fields must all agree; no label-only
fallback is accepted. Segment unwinding revokes source label authority.
This is capture provenance, NOT ownership of the physical writes.

Exact locally tested Git blobs a1444bd741c4c654509e39b6b90c4a099c968a30,
cf9679693166a2ccda4f63d353cfe1698ee7b1d5,
cd1cd0d2b4c4806278b2c8e5ccc03f618ce97ed7,
04fe6ff822d0c163fcb7c8a2a8699873ef3ac3bd:
GCC and Clang strict C++20, ASan/UBSan, no AVX/AVX2;
400000 scope transitions and 600005 caller/cursor cases per compiler,
plus all previous portable segment/fence regressions. Windows codegen
and actual gameplay remain unverified.

### Typed host completion write and IRQ delivery

Pinned SDK 4348a344eb86ae456e1ccf7d393085d720cc6ce6, command_processor.cpp
Git blob a54d6d8f460cc8155e2dc93806c5872e75483f11:
EVENT_WRITE_SHD (0x58) reads initiator/address/value, writes VGT_EVENT_INITIATOR
low six bits, then samples counter if bit 31 is set, otherwise uses value.
It aligns the physical address and implements all four endian modes.
INTERRUPT (0x54) reads the CPU mask, dispatches source 1 to CPUs 0..5 in
ascending order; higher bits are ignored. GraphicsSystem::MarkVblank
separately increments the counter and dispatches source 0, CPU 2.
The new typed native header contains no PM4 reader, Xenos enum, Vulkan
or register file dependency. Its injected SDK route executes the real
write/dispatch callbacks for synchronization-only mode; legacy host
rendering still follows the original implementation. The unchanged
PassSignalGate precedes both routes. No synthetic success, no new
blocking wait, no suppression of the other ring operations or vblank.

The exact source anchor hashes (FNV-1a, byte lengths checked against the
actual pinned SDK) are EVENT 951133d6f5b00aa4 (867), IRQ
3570f5642be21912 (488), EVENT gate 3700be283c8e63dc (175), IRQ gate
ffa0a4dfba94db37 (161), include 2a658d1f47e39450 (44).
The native header, source patch and test blobs are
3940f263a019f6c313bb720771da2cb11f50397e,
75326642c45a59dbe90e912ff3b2b8fb43b29f1c,
bec876fce25e3bbdbc8e35d058d260dbddd8ded9.
GCC/Clang local strict C++20+ASan/UBSan+no AVX/AVX2: 864000
typed delivery cases per compiler, including ordered two-word writes.
The exact patched SDK handler bodies were compiled in a mock
CommandProcessor with the pinned original swap semantics and actual
callback tracing, 928000 native-vs-legacy equivalence cases per compiler.
This does not compile the complete SDK or execute game GPU commands.
Patch fixture validated idempotence and rejection of five source
anchor drifts plus incompatible generated header, before any changes.

The native service now owns the delivery algorithm, but the original
ring still decides when to deliver. No proof of exclusive Vulkan
completion ownership has yet been made. Remaining prerequisites:
a verified issue-to-physical-submission tag association, a safe
cancellable progress path for nested Draw/Kick, one actual writer
per completion, independent guest callback scheduling and native
recovery semantics. Other physical EDRAM-content inheritance paths
remain unchanged. Full Windows preflight is still required.

### Independent initialization from multiple source ClearF rectangles

The independent surface importer previously rejected every non-full ClearF,
although the existing native target graph can establish initialization from
the exact union of partial rectangles. It now uses the same
OriginalClearCoverage half-open texel coverage algorithm, separately for
color/depth/stencil. Every selected aspect is validated before recording
coverage; a real rebind discards coverage even when the wrapper address
is reused. Different extents cannot combine into one initialized lifetime.
Draw and Resolve check the extent of the consumed aspects. Unselected
depth remains irrelevant to a color-only operation. No EDRAM pitch,
tile address, backing import or inferred full-image overwrite was added.
The existing stricter graph and shader/PSO checks remain authoritative.

Exact baseline Git blobs:
67f6ff71d9c2ebf44efb73d467d7def7c4815799 (epoch helper),
e4d281c598a071279f18ebcfa319de58a0b111cd (test),
b81cd95bbe9c1a38840bb55c9003127617537b91 (coverage),
d387b30a1db79b046900545889cae48356283f00 (resolve region).
The local and remote modified helper and test blobs match exactly:
00cd8ffad4f39246c32743b55a9338c9814a0b92 and
aa2ead802218bfc8bc9f703091ae48500b256bc9.
Both GCC and Clang with strict C++20 warnings, ASan/UBSan and no AVX/AVX2
passed 400000 new transitions and 2400000 aspect queries per compiler,
in addition to the original 250000 transitions and 1000000 aspect
queries. The independent oracle is a per-texel 64-bit bitmap for each
aspect of an 8x8 image. Closed/open target graph tests cover adjacent
clears, a missing column and changed extent. The new full graph tests
are not yet executed in Windows or the complete source checkout.
This broadens the EDRAM-independent path, not proof of all image
lifetimes or removal of the original timing owner.


### 2026-12-08 — sealed source completion authority

Continuation of main 524a02f8b9ace538e5ca4b9ef9a268d5670e9c50.
The previous live FinishLive path stopped issuing additional source labels
on a final prefix mismatch, but Completed/CompletedWriteback could still
return older labels from the same fence generation. A successful GPU fence
does not repair a contradicted source identity.

The production executor now validates the entire sealed prefix through
NativeSegmentSyncGeneration::ValidateSealedPrefix. An inconsistent submitted
prefix revokes the source-authority latch, including existing completed
labels, without poisoning the separate GPU resource lifetime fence. An
aborted live frame with already submitted checkpoints also revokes source
authority. A subsequent context/scene replacement cannot restore it.
An invalid not-yet-submitted boundary list with no matching ledger records
does not revoke otherwise valid authority. This is deliberately fail-closed
until an authenticated guest-service reset exists. It does not change the
physical memory-write, IRQ, or ring ownership, and it is not a transaction
lock for a future physical writer.

The exact baseline header Git blob 82ff338aed67a40fa7afe271891e091fb304b6ad
was reconstructed locally and hash-checked. Modified local and remote
header blob 7f837e35ba59cee687c29898ddf7bb14f0ffc1af matches. A focused
test of the new function passed 240000 cases each under GCC and Clang
C++20, -Wall -Wextra -Werror -pedantic, no AVX/AVX2, ASan/UBSan: 12
final-prefix conditions, before and after fence observation, including
ticket rollover, address/cursor/segment changes, lost writeback metadata,
wrong frame/device, and unexpected/truncated checkpoints. The same new
test body is integrated into ci/eor_native_segment_completion_test.cpp.
The entire Windows regression and game binary have not been built or run
in this pass. Existing manual Release workflow remains unchanged.

Pinned SDK 4348a344eb86ae456e1ccf7d393085d720cc6ce6 was re-read:
UpdateWritePointer captures a submission tag before publishing its index,
ExecutePrimaryBuffer tracks primary ring positions and passes the current
tag into indirect execution; the read-pointer writeback uses passed_tag_.
SetSignalGateTagged remains a void observer/gate, not a physical write
replacement. No gate was installed on incomplete source-tag evidence.
Next requirement: corroborate the original issue identity at the actual
ring submission, then transfer exclusive write and dispatch ownership with
a recovery/commit exclusion protocol and a cancellable pre-Present progress
path. Do not declare PM4, IRQ, EDRAM or Xenos fully retired.


### 2026-12-08 — ordered writeback transaction and recovery exclusion

Continued from bba3fa864915255c89d3f581b05bdaa50caf1b5f.
The native segment ledger now exposes ordered, exactly-once writeback
commit, requiring the complete immutable source boundary and an observed
real fence. It refuses missing witnesses, out-of-order requests, duplicates
and any history in which an undelivered checkpoint has been evicted.
A failed callback may be retried only if it produced no side effects.
The process-lifetime recovery authority serializes the bounded CPU
transaction against Revoke, which the existing original recovery hook
calls before its original body. The transaction callback must not wait
for GPU progress, dispatch IRQs or reenter capture/recovery. This is a
transaction primitive, not a complete source ownership transfer; no
production physical memory callback has been switched to it.

The locally tested modified header Git SHA dcb21b414585c66d64b13d642819db97bbc13cb4
matches the remote commit c09962c63de1ce8c9103fdf6add0d1406c560eb9.
GCC and Clang strict C++20, no AVX/AVX2, ASan/UBSan:
10000 ordered writeback trials, 514 ledger retirement cases, one missing
witness case and 1000 concurrent recovery trials per compiler. Repeated
240000 prior sealed-prefix cases per compiler on the new header.
The test callback simulates the memory transaction; it does not write
game memory. The new test body is included in the existing CI regression
(d2aa99419f5ceef597b7dc94408e90e2f8013233). Full MSVC and real Vulkan
runtime tests are outstanding. No manual Release workflow changes.

Re-read pinned SDK command_processor.cpp: EVENT_WRITE_SHD and INTERRUPT
still run after PassSignalGate. UpdateWritePointer and TrackSubmissions
associate submission tags with primary-ring indices, not unique original
writeback command provenance. Actual issue-to-submission identity and
exclusive ownership of both physical words must still be established.
Do not replace these paths with an unconditional native acknowledgment.


### 2026-12-08 — native guest memory delivery and independent constant depth tests

Continuation of dfb5d89b17c5eebe4c2d6cb33294540618ed19f8.
Re-read pinned SDK 4348a344eb86ae456e1ccf7d393085d720cc6ce6,
command_processor.cpp blob a54d6d8f460cc8155e2dc93806c5872e75483f11:
REG_TO_MEM, MEM_WRITE, COND_WRITE, primary read-pointer and scratch
writeback. The synchronization-only branches now call the shared
native guest memory service for actual load/store callbacks. Preserve
all existing signal gates, register access order, unsigned conditional
comparison against the unmasked reference, per-word sequence order,
32-bit address wrap and the distinction between encoded addresses
and unaligned raw byte addresses. The legacy host-rendering branches
are unchanged. Memory::store and store_and_swap were cross-checked
against include/rex/memory/utils.h. The command processor still owns
delivery timing; this is not exclusive Vulkan completion ownership.

Exact tested native guest signal header blob
01f2cc86106326a2456969c8ec70df7c101377e7; local/remote match.
GCC and Clang C++20 strict warnings, no AVX/AVX2, ASan/UBSan:
1400000 new memory-delivery scenarios per compiler. Independent byte
permutation and comparison truth-table oracles; actual SDK DLL not
compiled. Identical new regression body (2894 bytes, FNV1a f20040d4)
is inserted in the existing native segment CI test.
Rechecked patch 7bfe0813dd40e0b6fb5d335e17454f42281144b7 against
the exact pinned SDK text using an independent anchor simulation:
eight replacements, five required gates, idempotence, 13 rejected
anchor/gate mutations. This is not execution of the complete Python
source gate or MSVC build.

Opt-in hulk_eor_signal_witness adds bounded issue/execution witnesses.
The authenticated issue hook logs both physical packet header addresses
using SDK Memory::GetPhysicalAddress, only for the same virtual memory
base and valid physical addresses. The actual SDK EVENT_WRITE_SHD path
logs the physical executed packet, encoded destination and value after
delivery. This allows exact runtime matching rather than matching a
ticket number alone. The source mapping was checked in xmemory.cpp
blob bc997342658d2e0a433972f0c6121b8ee124a81f. No game trace has been
collected with this flag. Neither the trace nor the memory service
switches the timing owner or activates TryCommitWriteback.

EDRAM-independent admission now shares OriginalDepthReadsPrior with
the existing final target graph. Depth NEVER/ALWAYS do not consume
prior depth; an enabled depth test still requires a bound depth image.
Stencil stays conservative, the partial-clear open-prefix barrier
remains, and Draw does not credit full depth initialization. Resolve
still requires proved full contents. Actual inherited backing/handoff
paths and legacy synchronization remain unchanged. Local/remote
modified header blob 110d9ae9f205c179ed1588c21434b876cb691e3a; original
clear-coverage and Resolve region headers hash-verified against
b81cd95bbe9c1a38840bb55c9003127617537b91 and
d387b30a1db79b046900545889cae48356283f00. GCC and Clang, ASan/UBSan,
strict warnings and no AVX/AVX2: 1024000 focused depth admission
scenarios per compiler; matching test body added to the existing
epoch regression. Full graph/Windows integration not yet run.

Re-executed previously compiled sealed-prefix and ordered-writeback
focused regressions on both compilers. No full Windows compilation,
physical Vulkan game run, verified source-to-native completion trace,
or exclusive physical writer/IRQ transfer in this pass. The sole manual
Release workflow is unchanged. Do not claim complete EDRAM/PM4/IRQ/Xenos
retirement.


### 2026-12-09 — uniform native target initialization and checked register capture

Production commits 32100ebd8ae955e3a0e35a77688a61fd1d4793af and
14e7d1a52c6eb47d98ba7417140fdba95de62a43.

The #406 source trace shows a full 1280x720 color clear, followed by
a 640x360 4x color owner with identical sample area. The clear-only
handoff proof now carries normalized finite RGBA8 clear values to the
native scene executor. The existing exact layout/ownership/chronology
checks remain mandatory. Distinct physical RGBA8 UNORM targets can
be initialized directly with ClearRenderTarget instead of a sampled
fullscreen transfer. Nonuniform, unproved, or out-of-range values
continue through the established sampled path. No general removal of
EDRAM lifetime dependencies is implied. Added graph cases and actual
Vulkan readback regressions; these have not yet been executed.

Replay register capture now first attempts a checked 9712-byte
device read at +0x480, preserving the original BE decoders and all
register validity flags. On a failed read the original independent
reads are used. Early fixed state remains authoritative when supplied.
This reduces successful guest-memory read callbacks; actual gameplay
performance improvement has not been measured.

Locally executed GCC and Clang C++20 focused regression binaries,
strict warnings including -Wshadow, ASan/UBSan, -mno-avx -mno-avx2:
- Exact live-prefix source and test headers (Git blobs
  7fc78bb7295cb11e190cbe19b72f14abf44fc44a and
  7dcaa9c5246828b7e916a3d74c8b2c04402dd208): passed.
- Exact register-window header and standalone regression (Git blobs
  d87a70eb1ce3a4353150f1349d0bcadf34b8f7c1 and
  82b0dec7641a538b7f69fa2c3107e9a43220b59f): 4096 lifetimes,
  65536 exact slice comparisons per compiler, passed.
- Exact production register-decoder header blob
  5a35c713dfabb5010087f6c54659b690eb0f5017 with verified dependency
  blobs dcf859b409a1f34081d458464f1c4d56dc3aa536 and
  140215a2a96c7cae2fc57a264cbf0a4ff57b7981:
  focused CheckReplayRegisterWindow regression, 1024 paths per
  compiler, exact BE bits, validity and callback counts passed.

These are focused host tests, not a full MSVC build, actual Vulkan
readback execution or a gameplay trace. Latest completed Windows
Release is #408, 0a0b035bf3bad99969df0e9d73b4af3135efe876.
The manual workflow remains unchanged. No exclusive physical writer
or IRQ ownership transfer is claimed.
