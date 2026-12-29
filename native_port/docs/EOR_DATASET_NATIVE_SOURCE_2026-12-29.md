# NativePC Dataset source and owned parsed views — 2026-12-29

## Authenticated USA source

`OriginalDatasetArchive` selects a full-USA `INDEX.IND` paired with the
same physical directory as the selected graphics archives. It requires the
pinned global USA index, the exact 1,114-entry `Datasets` group, and verifies
that every indexed extent fits inside the selected `DATASETS.ARC`.

The archive API keeps exact packed reads separate from decoding:

- `ReadPackedResource` returns the exact indexed bytes.
- `ReadDecodedResource` applies the bounded native Dataset envelope and
  ZIP/DEFLATE decoder.
- `ReadParsedDatasetResource` on `NativeOriginalArcGameRuntime` additionally
  parses the declared named-group framing and returns an
  `OwnedDatasetDocument`.

The owned view retains the decoded group stream and the value-owned group,
record-ID, size, auxiliary-word and body-offset metadata. Its `BodyBytes()`
method checks the requested extent against the owned storage. No temporary
borrowed parser span escapes into worker queues or caller APIs.

## Verified broad-corpus reproduction

The 2026-12-29 native reproduction used the USA global index
`index(1).ind` (SHA-256
`ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d`) and
`DATASETS.ARC` (SHA-256
`4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede`).

| Measure | Verified broad pass |
|---|---:|
| Indexed resources | 1,114 |
| ZIP/DEFLATE local records | 14,225 |
| Resources containing ZIP/DEFLATE blocks | 76 |
| DEFLATE output bytes | 929,565,120 |
| Total group-stream bytes, including initial raw prefixes | 1,262,986,678 |
| Named groups | 3,926 |
| Embedded records | 71,952 |
| Empty group streams | 77 |
| Unresolved frames / trailing bytes | 0 |
| Native-vs-Python/zlib mismatches | 0 |

A separate strict scan reported 65 accepted chained resources, 11,245
blocks and 734,601,240 output bytes. Its exact 11 excluded resource IDs and
additional acceptance predicate are not yet present in the checked-in source.
These two measurements are different acceptance methods and must remain
separately labelled. Do not force-decode incidental `PK` signatures.

## USA index binding for embedded records

The archive owner now retains the complete group table from the same pinned
USA `INDEX.IND`. Before a decoded resource is returned, the native runtime
also computes the established EoR archive-name CRC from the envelope's inner
resource name and requires it to equal the outer indexed resource ID. An
independent full-corpus scan checked this identity across all 1,114 USA
Dataset entries with zero mismatches.

Before `ReadParsedDatasetResource()` returns an owned document, the native
runtime validates every parsed group/resource pair against the same table:

- the named group must exist in the authenticated USA index; matching
  uses ASCII case folding because embedded names such as `wavebanks` are
  lowercase while the index may store `WaveBanks`; case-fold collisions in
  the authenticated index are rejected as ambiguous;
- the embedded resource hash must occur exactly once in that group;
- the embedded body size must equal the indexed resource extent;
- the body span must remain inside the owned decoded group stream.

The index decoder already enforces strictly increasing resource hashes
within each group, so the runtime uses a lower-bound lookup rather than a
linear scan through thousands of entries. The native fixture test covers
valid binding and rejects missing groups, missing IDs, duplicate IDs and
mismatched extents.

An independent exact-byte census of the recovered USA archive compared all
71,952 embedded records against their indexed group records: zero missing
groups, zero missing IDs, zero size mismatches and zero out-of-range bodies.
This validates resource identity and framing; it does not make arbitrary
class-specific bodies into live native objects.

A separately recovered and tested class-specific decoder now handles six
USA BruceBreakable QuickData classes (`Data`, `Stage`, `Particle`,
`AlignedParticle`, `Pickups`, and `BreakForce`). It authenticates the
outer `QuickDatas` resource ID and exact indexed size, checks the
class-fixup/string graph, validates declared nested resource links, and
returns typed read-only values through
`NativeOriginalArcGameRuntime::ReadBruceBreakableQuickDatas()`.
All 818 unique source records and 2,567 embedded group occurrences were
cross-checked byte-for-byte against the same `QUICKDAT.ARC` resources.
See `EOR_BRUCE_BREAKABLE_QUICKDATA_2026-12-29.md` for the exact layout
and corpus evidence. This does not instantiate breakables or create a scene.

## Mode-2 reference-only resources

USA 826719A0 dispatches mode 2 to `LoadOriginalDatasetReferences` (rather
than the named-group entry loader). A bounded native parser now handles that
separate wire shape:

- the second 32-bit Dataset header word is the owner-block count;
- each block is a NUL-terminated printable owner name;
- a big-endian 32-bit reference count follows;
- that many big-endian 32-bit resource IDs follow, in source order.

`NativeOriginalArcGameRuntime::ReadDatasetReferenceList()` returns owning
owner-name/reference-ID vectors. Duplicate IDs and repeated owner blocks are
preserved. Truncated names, counts beyond the remaining payload, configured
limit violations and trailing bytes are rejected. The parser does not resolve
owner names to runtime singleton pointers and does not activate or construct
the referenced objects; those operations still require the original owner
registry and factory/lifecycle integration.

**Corpus limitation:** the pinned USA `DATASETS.ARC` contains 1,114 resources
and all 1,114 have mode 1; this corpus therefore supplies no real mode-2 body
for a byte-for-byte replay. The mode-2 parser is covered by bounded synthetic
fixtures and is grounded in the recovered USA 826719A0 loader. Do not count
that as retail mode-2 corpus validation.

## Remaining semantic boundary

The implemented chain is:

`USA IND/ARC authentication -> packed resource -> bounded Dataset envelope ->
raw/ZIP block decoding -> named-group framing -> USA index group/ID/size
binding -> owned record/body views`.

The following are not yet established by this decoder:

- the generic class factory and schemas for `Objects`, the remaining
  non-BruceBreakable `QuickDatas` classes, `Models`, `Animations`,
  `Skeletons`, `PclEffects`, `Sounds`, `ShaderEffects` and other
  non-Havok groups. The six BruceBreakable QuickData classes listed above
  are now decoded but remain read-only values;
- native construction and lifecycle of Havok virtual objects from the
  validated serialized packfile identities; envelope/fixup inspection is not
  a live `hkpWorld` or solver;
- complete owner/factory lookup and typed cross-group reference resolution;
- runtime instantiation and lifecycle of those resources;
- scene construction, material/pass selection, full simulation and Present.

The restored USA reader, compressed-stream, Dataset lifecycle and entry-loader
algorithms remain research evidence and are not interchangeable with a native
Windows ABI. Their callbacks and guest-address-space operations require
explicit native services backed by verified call sites. This source layer does
not constitute a playable-game claim.
