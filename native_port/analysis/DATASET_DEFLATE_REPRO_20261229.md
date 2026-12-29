# USA DATASETS native DEFLATE reproduction — 2026-12-29

This note records the exact scope of the native bounded decoder added to NativePC.
It is a continuation of the existing USA dataset reader, not a replacement for
the recovered Xbox reader/lifecycle work and not a typed body converter.

## Pinned input identity

- DATASETS.7z parts were joined in their existing order.
- Joined 7z SHA-256: d5f02054c34e564ce54a9f13f35441292c368711fff547e55ce23f3293372912
- Extracted DATASETS.ARC SHA-256: 4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede
- USA global index: index(1).ind, SHA-256 ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d
- DATASETS group: 1,114 entries. The index and ARC are the same authenticated family used by NativeOriginalArcGameRuntime.

Do not substitute indexXBOX360.ind, index.ind, PC index variants, or update indices.
Their group tables differ. The NativePC archive reader keeps the full USA index
SHA pin and archive extent checks.

## Native implementation

- eor_dataset_deflate.cpp implements bounded raw RFC 1951 stored, fixed-Huffman
  and dynamic-Huffman decoding without zlib/gzip framing or a runtime dependency.
- The Huffman completeness and distance-symbol limits follow the recovered EoR
  decoder behavior. Invalid/oversubscribed trees, reserved symbols, bad matches,
  truncated blocks and output-limit overruns fail closed.
- DecodeZipLocalRecord validates the local-file signature, method, flags,
  compressed/uncompressed extents, full record coverage, output size and CRC
  when the source CRC field is nonzero. Encrypted and data-descriptor entries
  are rejected rather than guessed.
- DecodeDatasetResource reads the original big-endian envelope, resource name,
  initial raw prefix and length-prefixed raw/ZIP blocks. The default trailing
  padding allowance is zero; a caller must explicitly select a bounded all-zero
  suffix allowance where separately proven.
- ParseDatasetGroups invokes the existing named-group framing codec and checks
  the source-declared group count. Record bodies remain opaque and in source
  order. No whole-body endian swap, inferred pointer fixup, or class guess is
  performed.
- OriginalDatasetArchive::ReadDecodedResource now makes this path available
  directly from the pinned USA DATASETS.ARC. NativeOriginalArcGameRuntime exposes
  the same operation to native game-data consumers.

## Reproduced corpus result

All 1,114 indexed resources were processed with the strict default of zero
trailing padding. The independently parsed named-group counts and the native
decoder agree for every resource.

| Measure | Result |
|---|---:|
| Resources | 1,114 |
| ZIP/DEFLATE local records | 14,225 |
| Resources containing ZIP/DEFLATE blocks | 76 |
| DEFLATE output bytes across those records | 929,565,120 |
| Total resulting group-stream bytes, including initial raw prefixes | 1,262,986,678 |
| Raw outer blocks | 0 |
| Named groups | 3,926 |
| Embedded records | 71,952 |
| Empty group streams | 77 |
| Trailing bytes or unresolved frames | 0 |
| Native-vs-Python/zlib mismatches | 0 |

Independent Python/zlib reconstruction checked each resource's decoded length,
CRC-32, ZIP block count, declared group count, exact envelope consumption and
named-group framing. A per-resource digest over ordered resource ID and decoded
group-stream SHA-256 was:

e23efab113ecb0854b34498b0ce9e770abe472114a6d9a39b853e8ab7a2dbbdb

The 77 empty group streams are valid empty resources with zero declared groups;
they are not passed to ParseGroups as invalid zero-length documents.

## Do not collapse the historical and current strict counters

The reproduced 76-resource / 14,225-block result matches the wider historical
checkpoint #222 corpus run. It does not replace the separately reported newer
strict subset of 65 / 1,114 and 11,245 blocks. The strict report's exact 11
excluded resource IDs and its additional acceptance predicate were not present
in the checked-in source or the mounted checkpoint used for this reproduction.
Keep both measurements labelled by method until that exact strict predicate is
recovered. Do not force-decode the 11 PK-signature candidates or silently widen
their indexed extents.

## Validation

- The native decoder and existing group codec compiled with GCC and Clang using
  C++20, -Wall -Wextra -Werror.
- The synthetic decoder suite passed under AddressSanitizer and
  UndefinedBehaviorSanitizer with both compilers.
- Synthetic coverage includes stored/fixed/dynamic DEFLATE, long backward
  references, CRC-32, bounded ZIP records, multiple Dataset blocks, all-zero
  suffix policy, group-count mismatches, reference-only mode rejection and
  malformed/truncated input.
- The native corpus run and independent Python/zlib reconstruction passed on
  the pinned USA archive. The private Windows host workflow has not yet run on
  this commit, and this decoder is not evidence of a playable game.

## Remaining integration boundary

The decoder closes:

authenticated USA IND/ARC -> packed resource -> bounded Dataset envelope ->
DEFLATE/ZIP blocks -> named-group framing and verified group count.

It does not yet implement typed Dataset class bodies, pointer/reference resolution,
resource owner factories, scene construction, ShaderEffects conversion, or the
gameplay frame loop. Those consumers must be implemented against the existing
USA function and call-site evidence, without changing body bytes speculatively.
