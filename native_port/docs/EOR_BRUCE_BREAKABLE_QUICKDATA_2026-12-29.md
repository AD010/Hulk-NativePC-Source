# NativePC USA BruceBreakable QuickData decoder — 2026-12-29

## Scope

DecodeBruceBreakableQuickData() is a bounded, read-only decoder for exactly six USA QuickData classes whose QDMetadatas schemas were independently recovered and compared between the _app_ and global metadata resources. It is not a general QuickData/Object decoder and does not instantiate gameplay entities, Havok bodies, scene transforms, or render submissions.

The group-level helper consumes an OwnedDatasetDocument produced by ReadParsedDatasetResource(). It scans only the named QuickDatas group and returns records whose root class is BruceBreakableData; other QuickData root classes remain opaque. NativeOriginalArcGameRuntime::ReadBruceBreakableQuickDatas() exposes this path on the canonical USA archive runtime.

The caller must pass the authenticated full-USA index group table. Each decoded record is checked against the QuickDatas index entry by both resource ID and exact byte length. Nested resource references are resolved in their named index groups before a typed result is returned. Zero-valued optional resource IDs are preserved as absent references.

## Exact source inputs and metadata identities

- USA INDEX.IND: SHA-256 ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d.
- USA DATASETS.ARC: SHA-256 4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede.
- USA QUICKDAT.ARC: SHA-256 0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb.

Each of the six class metadata records occurs in both _app_ and global; the two bodies are byte-identical for each ID:

| Class | QDMetadatas resource ID | Body bytes | SHA-256 |
|---|---:|---:|---|
| BruceBreakableData | 9e3a10af | 912 | 7b4735ee499f010795f5995eb1aa9766dbaadf33afc9cd69417f66cca745b649 |
| BruceBreakableStage | 6bf3f4d9 | 1424 | 95dbbf6cd4277a08c58e4810ee53a77e6cb719d6bfd1b5c1d5659ef836891e72 |
| BruceBreakableParticle | 52664003 | 392 | a7d81eb507d8f8017d5c3a7d5152c81a4d24dbd2bbc1009e22a71587791c4420 |
| BruceBreakableAlignedParticle | bd344f53 | 476 | a24548756bcac09dbf9869d90e51095720fcd604c4f55fdf705a2eb23e561cb1 |
| BruceBreakablePickups | 41ba2835 | 436 | b39b097d9ada0ff537034e45faf4e1cd9f829e1d5cd09b71b3d225131bda815b |
| BruceBreakableBreakForce | bab06b49 | 360 | fa3b8803f2fd04dd7f68b344e0db00756de0f59e9959d732d720d6dc265e034a |

## Recovered body layout

Offsets below are byte offsets from the beginning of each class object. All words and floats are big-endian in the USA serialized payload. u32 fields that the metadata declares as booleans are retained as their original 32-bit values; the decoder does not impose guessed boolean semantics.

| Class | Bytes | Fields |
|---|---:|---|
| Data | 60 | +4/+8/+12 object types (s32); +16 object count (s32); +20 LOD distance squared (float); +24/+28 flags; +32/+36/+40 target priority, weakness and faction (s32); +44 unbroken skeleton (Skeletons); +48 MOPP override (HavokMopps); +52 Animation ID array; +56 Stage object array. |
| Stage | 92 | +4 carryable type; +8/+12/+16 throwable/attackable/weaponizable flags; +20 health; +24/+28 invincible/pushover flags; +32/+36 chain damage/radius; +40 chain damage type; +44 model (Models); +48 Havok (Havoks); +52 raw instance word (not yet identified as a resource reference); +56/+60 submodel indices; +64 hit sound (Sounds); +68 hit particle (PclEffects); +72 break sound (Sounds); +76/+80/+84/+88 arrays of Particle, AlignedParticle, Pickups and BreakForce. |
| Particle | 20 | +4 break particle (PclEffects); +8/+12 original limpet/mortal flags; +16 submodel. |
| AlignedParticle | 40 | +4 break particle (PclEffects); +8/+12 original limpet/mortal flags; +16 position offset (QDVec3); +28 direction (QDVec3). |
| Pickups | 24 | +4 submodel; +8 carryable type (s32); +12 break sound (Sounds); +16 break particle (PclEffects); +20 weaponizable flag. |
| BreakForce | 24 | +4 submodel; +8 force (QDVec3); +20 world-relative flag. |

The decoder validates the 72-byte outer header, exact payload/footer extents, class-fixup table and string arena, per-object class and extent, object-array counts, non-overlapping object/array ownership, zero-only unowned payload bytes, all declared resource links, and exact relocation-footer coverage. Unknown class names inside a matching BruceBreakableData graph are rejected. Non-target root classes return nullopt and are not interpreted.

## Corpus verification

- All 818 unique QuickDatas resources whose root class is BruceBreakableData were decoded by the C++ implementation.
- The typed object census is: 818 Data, 1,709 Stage, 169 Particle, 798 AlignedParticle, 1,228 Pickups and 174 BreakForce records.
- The combined original QuickData payload bytes for those 818 resources total 505,220 bytes.
- An independent byte-for-byte crosswalk found all 818 resources in the DATASETS QuickDatas group occurrences: 2,567 occurrences, zero missing IDs and zero body-byte mismatches versus the corresponding QUICKDAT.ARC indexed records.
- Synthetic regression tests cover field decoding, group-level dispatch, absent groups, malformed record extents, malformed header/footer, missing nested resources, mismatched outer ID/size, and unrelated root-class rejection.
- The local prototype was compiled with GCC and Clang C++20 warning flags including -Werror; synthetic tests passed under both. AddressSanitizer/UndefinedBehaviorSanitizer passed the synthetic fixture and all 818 original QuickData bodies.

The private corpus bytes are not committed to the public source repository. The public regression uses synthetic data; the checked-in implementation is the same decoder exercised by the local 818-record replay.

## Remaining blockers — not implied solved here

This code makes a verified class-specific read-only view available to the original archive runtime. It does not recover the generic Objects class factory/owner graph, transform/placement rules, instance pointer semantics, object construction/destruction, breakable state transitions, Havok entity creation, collision/constraint setup, material-pass selection, a scene-to-Draw producer, or a gameplay Vulkan frame/Present. Other QuickData classes remain opaque. A standalone zero-Xbox NativePC executable, full worker/TLS/scheduler and hkpWorld, authentic world streaming, UI/input/camera/audio/save lifecycle, PE dependency audit and end-to-end gameplay acceptance remain separate release gates.
