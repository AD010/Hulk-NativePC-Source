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
