# Original EoR BruceBreakableData corpus migration, 2026-12-03

Read-only schema recovery from both pinned QDMetadatas and QuickDatas ARC
generations; not a live-game feature. Six matching native metadata
descriptors specify all 32-bit fields and vector members:

Data 60 bytes, Stage 92, Particle 20, AlignedParticle 40, Pickups 24,
BreakForce 24. Member name, reflected type, offset, array flag and extent
are compared between original PC and Xbox. The object class slot is zero
before the class fixup. Array offsets refer to a contiguous payload with
the element count immediately preceding it. Every class instance must be
reachable from the root; no overlapping array extents or nonzero unowned
bytes are accepted. Strings and truncated display names remain unchanged.
The original index authenticates record identity, not the possibly
truncated 32-byte QuickData header name.

The original record header is 72 bytes. Class fixups are pairs of u32
offsets after the typed data region. The class string table is not swapped.
The final u32 footer begins with fixup byte count + 1 and the typed data
length. Subsequent tokens mostly identify array fields with low bits
retained. Their full runtime meaning is not established. Four Xbox
records use an additional token 17 (10345d43, 1f144532, 216cb1ad,
960fb8e6) and are deliberately excluded from candidates.

Real original corpus checks:
246/246 PC and 814/818 Xbox root records roundtrip exactly;
814 private candidate files total 501560 bytes.
Candidate Xbox graph counts: 1701 stages, 793 aligned particles,
164 particles, 1219 pickups, 157 extra break forces.
Eight local unittest checks passed: exact roundtrip, wrong index
generation, truncated data, invalid array target, absent model ID,
invalid class fixup, unsupported footer, corrupted footer prefix.

Each accepted record's declared typed references to Models, Havoks,
HavokMopps, Animations, Skeletons, Sounds and PclEffects resolve in
its source index. Dependencies.json reports them by category, ID and
presence in PC index. Across candidate records the missing unique
IDs are 1264 models, 1244 Havoks, 7 animations, 7 skeletons, 50 sounds,
50 particle effects and one MOPP. Only 100 candidates have all of
these direct IDs present in the PC index, which is not binary
compatibility or transitive dependency closure. Submodel IDs and
instance IDs are not asserted to be global resource IDs.

Run tools/breakable_codec.py --help for private source paths.
The Xbox QuickData generation is the older pinned 46e6... index, not
ad224... USA. Same-ID physics assets in a different generation are
not automatically certified compatible. No converted game payload
or private binary committed. The converter does not install a world
sidecar, add an ASI hook or claim gameplay equivalence. Full native
loader and footer decoding, transitive resource migration, destruction
logic and visual acceptance still required.
