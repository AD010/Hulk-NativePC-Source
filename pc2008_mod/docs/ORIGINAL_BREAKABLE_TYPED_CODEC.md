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
The final u32 footer is a native relocation instruction stream. The
original PC function 0x580c34 dispatches on low bits: 0 adds the base to
one lane, 2 to two adjacent lanes (0x580cc2), 3 to three (0x580c9e).
Opcode 1 reads count=token>>2 and a separate aligned offset via 0x580bd5;
0x580cd8 applies the base to the run. The first two words encode a run
covering every u32 in the class fixup table. Token 17 means four lanes,
not an offset of 16. The four formerly excluded records (10345d43,
1f144532, 216cb1ad, 960fb8e6) use (17,232) for the four adjacent array
pointers at offsets 232,236,240,244. Require exact set equality between
expanded relocations and independently typed array-pointer/class-fixup
lanes, with no duplicates. All four opcodes occur in the original corpus.

Real original corpus checks:
246/246 PC and 818/818 Xbox root records roundtrip exactly;
818 private candidate files total 505220 bytes.
Candidate Xbox graph counts: 1709 stages, 798 aligned particles,
169 particles, 1228 pickups, 174 extra break forces.
Ten local unittest checks passed, including the formerly rejected record,
all four footer opcodes, and seven malformed relocation streams.

Each accepted record's declared typed references to Models, Havoks,
HavokMopps, Animations, Skeletons, Sounds and PclEffects resolve in
its source index. Dependencies.json reports them by category, ID and
presence in PC index. Across candidate records the missing unique
IDs are 1270 models, 1249 Havoks, 7 animations, 7 skeletons, 50 sounds,
51 particle effects and one MOPP. Only 100 candidates have all of
these direct IDs present in the PC index, which is not binary
compatibility or transitive dependency closure. Submodel IDs and
instance IDs are not asserted to be global resource IDs.

Run tools/breakable_codec.py --help for private source paths.
The Xbox QuickData generation is the older pinned 46e6... index, not
ad224... USA. Same-ID physics assets in a different generation are
not automatically certified compatible. No converted game payload
or private binary committed. The converter does not install a world
sidecar, add an ASI hook or claim gameplay equivalence. Full native
loader acceptance, transitive resource migration, destruction
logic and visual acceptance still required.
