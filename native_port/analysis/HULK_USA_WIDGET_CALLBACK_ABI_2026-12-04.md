# USA EoR menu callback ABI, 2026-12-04

Pinned mapped USA image SHA-256:
aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
Original PC executable SHA-256:
6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233.
The original bytes were locally inspected with LLVM PowerPC64
disassembly. No executable bytes are included in this source report.

- 825B8270: parent/symbol passed to 826DC870, out pointer at
  stack+80, null returned on failed lookup.
- 825BAAC8: tests owner+16 mask 0x20000000, resolves method
  825B9528, writes owner to context+20, invokes 825EA1B8,
  releases returned result via 826B2028 and returns 1 or 0.
- 825BAC08: resolves the same method, sets context+20, invokes
  825EA1B8 and returns the actual result; it does not execute
  the disabled-owner bit test or result-release path. Keep existing
  conservative admission until direct-entry UI behavior is proven.
- 825B9528: resource+24 participates in the first lookup key
  via EQV with context+0, then unmodified symbol fallback, then
  owner vslot+8 type and type+40 fallback. Keep original method lookup.
- 8271D340: uses string at this+496, checks 826C0480 and
  this+535, assigns via 826C0D90; virtual calls +452,+448
  when this+372 is null, then +440 with argument 1. Clears +535.
- 8271AA60: Hide/Show reads this+228, invokes attached object
  vslot+64/+60 and own +188/+184 flags; writes this+176 at
  8271AB14, conditionally notifies via 825B9E38 at 8271AB30,
  invokes own +412 at 8271AB48.

These synchronous original setters may execute arbitrary original
virtual callbacks. The previous page implementation authenticated
ancestry once, then ran multiple engine calls with the cached addresses.
The new code authenticates the root/group/row/leaf immediately before
and after each call and checks all remaining slots before reporting
success. Restore also reauthenticates before visibility mutation
following text mutation. This prevents stale-owner writes; it is not
evidence that the original game has already exhibited this failure.

RECTLIST scope: direct relative branches scanned over .text
0x821B2000..0x82D61523. 2 to indexed count wrapper 82676288,
3 to nonindexed 826762C0, 14 to immediate 826762E8,
2 to XDK DrawVertices 8288DF30 and 6 to 8288E318.
These counts include the wrappers' own calls. Indirect dispatch
and branch veneers are not exhausted. Do not infer absence of
RECTLIST from the direct-branch census or fabricate its fourth
vertex. Existing unsupported-mode checks remain.

No change to the workflow, original binary, game assets, or PC bridge.
New regression checks synchronous ownership loss; Windows game UI
and full matching decompilation remain unverified.

## Immediate lens flare and remaining primitive census

ELensFlareShader method 0x82665288 calls material binder 0x82642c68
at 0x8266535c. At 0x82665364/6c/74 sets stride=48, count=1, primitive=1;
BL Begin wrapper at 0x826653b8, copies 48 bytes from stack+80, then
BL End wrapper at 0x826653cc (entry LR 0x826653d0). Begin wrapper
passes r4/r5/r6 to XDK 0x8288d458 and stores at +28/+32/+36.
Previous immediate capture rejected primitive 1. Admit this exact
layout only with actual wrapper-entry LR and six source instruction
observations plus existing live declaration and byte-count checks.
Native point-list still requires authentic shader/PointSize, sampler,
state and ownership admission. No synthetic quad or replacement shader.

Of 14 direct immediate-wrapper branches, 8 explicitly pass primitive
6 (82652570,82652cb8,82668e2c,8266c6f8,8266d808,8266dee4,8266f258,
8268c038), 3 pass 13 (82662904,826695a8,8266a0a0), 1 passes 1
(826653b8), 2 forward a runtime primitive (826516a8,8265194c).
RECTLIST usage remains unresolved. Another indexed count wrapper
82641618 uses r4 topology, r9 primitive count, r8 start index and
the same 820252d8 table before BL 8288e318 at 82641648. No constant
topology is inferred. New capture regressions cover missing entry
proof, wrong layout/count and corrupted instruction proof. GPU effect
visibility and the complete C++ integration are not yet tested.

## Dynamic topology refinement and rejected immediate metadata

Reopened the pinned original mapped image (same SHA-256) and disassembled
82651680..826516c4 and 82651858..82651974. The first helper forwards
r4 topology and r5 count, fixes stride at 12, copies count*12 bytes,
then calls End at 826516bc. No direct relative branch to its entry was
found in the original .text census; indirect entry remains possible.
The second helper is directly called by Debug method 82651978 at
82651a7c. It reads record properties 100 (data), 101 (element count),
102 (optional topology selector, default zero) via 82651cd0/1d30/1d90.
At 826518c4..826518f8 the exact selector map is 1->6, 2->2, 3->3,
all other uint32 values->4. Calls Begin at 8265194c and End at
82651960, stride 12. Therefore this dynamic path cannot select RECTLIST.
Source property 103 selects an additional binding; no unsupported
resource type or line rasterization semantics are inferred from it.
The original table 820252d8 confirms element coefficients for primitive
1=(1,0), 2=(2,0), 3=(1,1), 8=(3,0). RECTLIST remains unsupported:
three input vertices are not sufficient proof of its fourth output vertex.

Capture previously discarded all primitive/stride/count metadata when
unsupported EndVertices topology failed admission; the resulting
font-oriented error did not identify what was actually requested. Retain
only checked wrapper metadata (no game bytes) after the device, declaration
reference and allocation extent agree. Private rejection JSON now records
that metadata and separates unsupported rectangle/line/point paths from
payload capture failure. No newly unsupported topology is admitted.
This change is a diagnostic improvement and verified source enum recovery,
not a line or rectangle rendering implementation. Windows compile and GPU
acceptance still outstanding.

## Source-pinned native lines

The original 0x82651858 helper was disassembled again. Its 12-byte
position-only stream passes the already-decoded primitive and count at
82651934/38/3c, BL 8265194c, BL End 82651960. These exact words are
checked at capture, with the actual outer LR 82651964. The native
line-list mapping keeps ordered endpoints; strip n produces 2*(n-1)
indices. The other generic wrapper remains unadmitted for lines.
Original XDK initializes device+10604 to 8 (li r9 at 828a09d8,
stw r9 at 828a09f0), corresponding to PA_SU_LINE_CNTL 0x2282.
The captured fixed group begins at 10596, so 0x2283 is +10608.
The native line path requires this default width, zero stipple and
first-vertex provoking convention; it rejects unsupported state.
The use of ordinary Vulkan line rasterization is a candidate, not
pixel-exact validation of the Xenos coverage rule. Both source topology
and host line topology are verified through upload, PSO and final
DrawIndexed; lines cannot authorize fullscreen coverage or font
classification. No RECTLIST fourth vertex has been invented.
Integrated build and real line pixel readback remain required.

The original device initializer also sets provoking-last (ORIS r7,r11,8
at 828a09e8, store to device+10564 at 828a0a0c, PA_SU_SC_MODE_CNTL
0x2205 bit 19). Rejecting that bit would block the default XDK state.
Instead the line PSO requires an original fragment module with no Flat
interpolation decorations (including struct members). Only then is
first/last provoking convention immaterial to interpolated attributes.
This does not certify Vulkan's line coverage or sample locations.
