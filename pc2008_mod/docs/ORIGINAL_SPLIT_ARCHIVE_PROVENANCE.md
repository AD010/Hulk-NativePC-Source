# Original split archives: verified owner inputs

These are source provenance metadata, not redistributed game data. Use the owner-provided library volumes rather than requiring a repeated upload. Do not classify a file as absent until split-volume names have been checked.

| Original archive | Library volumes | Combined 7z SHA-256 | Extracted ARC bytes | Extracted ARC SHA-256 |
|---|---|---|---:|---|
| TEXSTREA.ARC | TEXSTREA.7z.001 (471859200 bytes), TEXSTREA.7z.002 (252506863 bytes) | 6907417d71dbafc2fa72f09845d6b90940d9e4511a18aeccf189102c2653719a | 1330443104 | 4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229 |
| DATASETS.ARC | DATASETS.7z(1).001 (262144000 bytes), DATASETS.7z.002 (63390892 bytes) | d5f02054c34e564ce54a9f13f35441292c368711fff547e55ce23f3293372912 | 582239200 | 4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede |

A duplicate DATASETS.7z.001 is present in the library. Use the exact recorded first volume above or verify the joined digest before accepting an alternative.

## Exact directory witnesses

- TEXSTREA.ARC: 5836 entries; indexed end 1330125988. Every directory entry's ID, offset and size matches both index(2).ind (ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d) and indexXBOX360.ind (46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820).
- DATASETS.ARC: 1114 entries; indexed end 582160275. Full directory matches index(2).ind. The older indexXBOX360.ind has matching entry count and end but fails the full directory comparison. Do not use its dataset offsets merely because the size matches.
- A complete 7z extraction and SHA-256 verification are required. A partially extracted file must not enter any conversion.
- Archive directory compatibility is not proof of Xbox texture tiling, mip layout, material or dataset payload conversion.

## New inputs verified 2026-12-03

| File | SHA-256 | Result |
|---|---|---|
| PCLEFFEC(2).ARC | a62c8270a430d2a16aa5a078205ff1f118c207751ddff35c3e5772454ebeae31 | Xbox 365 records; byte-identical to previous PCLEFFEC.ARC and PCLEFFEC(1).ARC |
| SURFACED(1).ARC | 432da3cfab0c2adc268afd49831360c8bfd90933630718702582b1681de4c1a9 | Xbox 12 records; duplicate of uploaded SURFACED.ARC |
| TONEMAPC(1).ARC | 4d8504e59e12df1c930f18b5ff45aa2091d038bc96ea69e3b61bf418a47c816e | Xbox 25 records; typed converter verified all 24 common PC records and one additional source curve |
| BINARIES(1).ARC | a16e022296c62f5f61011353c93c679de2310c0d026599eb7219c4aa8f5d3ab3 | Xbox 1 record |
| AUDIOSTR.ARC / NAVMESHE.ARC / PS2SOUND.ARC | 66687aadf862bd776c8fc18b8e9f8e20089714856ee233b3902a591d0d5f2925 | 32-byte zero archives; corresponding original index groups empty |

Original PC PclEffects and SurfaceDatas have 310 and 9 entries respectively. The three known particle uploads and two known surface uploads are not those PC archives. This is a content check of the named inputs, not a claim that no PC copies exist elsewhere.

No live game or final installation certification is implied.
