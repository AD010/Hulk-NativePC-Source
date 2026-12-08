# USA DATASETS archive family audit — corrected regional provenance
Read-only source audit; no game payload exported or runtime behavior changed.

## Correction to the initial 2026-12-08 audit
The previous 1082/1114 strict result was caused by using an incompatible IND,
not malformed retail DATASETS allocations. The permissive slot decoder is
for cross-version forensic investigation only, never required for this USA
archive. Do not port its tail-extension or size-mismatch tolerance into the
runtime loader.

Actual owner-supplied raw files:
- index(1).ind, index(2).ind, index(3).ind: SHA256 ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d (identical; pinned USA index).
- indexXBOX360.ind: SHA256 46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820 (different index revision; specific release region unproven).
- index.ind: SHA256 b59f5a3b519b63145f44f964eb2587f54097ab30936b807190e9ba10ef1060c6 (third Xbox index, 1111 datasets; not compatible with the checked USA DATASETS).
- default(2).xex: SHA256 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0, XEX2 security region mask 000000FF (NTSC-U).
- default.xex: SHA256 ede8b62b5d4d0357ace2e08caf06a6bd702783d1a9b036bbf405124bd84f3351, security region mask 00FF0000 (PAL). This proves the XEX region, not the exact provenance of the alternate IND.
- DATASETS.ARC (extracted from DATASETS.7z.001/.002): 582239200 bytes, SHA256 4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede.

Strict raw USA IND scan: 1114/1114 records, 71952 embedded entries, zero size differences, zero extra bytes beyond indexed extents, zero trailing zero padding exceptions. Alternate IND: 1082/1114; third IND: 3/1111.
The USA and alternate IND differ in exactly three groups: Animations (1849 differing metadata records, three changed sizes), QuickDatas (2369 differing records, one changed size), Datasets (32 differing records, all changed sizes). All other 23 group tables are identical, including Models, Textures, TexStreams, ShaderEffects. Existing graphics-only alternate-index acceptance need not be widened or removed on this evidence.
All four apparent embedded size differences disappear with USA IND:
- Animations 1508F92A: alternate 1790, USA and embedded 1854.
- Animations 17191A7E: alternate 1987, USA and embedded 1939.
- Animations 4BBCD6F7: alternate 1902, USA and embedded 1890.
- QuickDatas 481209DD: alternate 31660, USA and embedded 31460.
UI dataset 891542DA: USA 1005876 bytes; alternate 1005839 bytes.
## Standalone ARC content agreement
All unique embedded animation and QuickData SHA256 hashes were compared with standalone bytes at actual IND offsets.
- ANIMATIO.ARC: b32efebbe7d07e1675614af25b2e38600633f8588756967980fb1a9b6af96791; 1978/1978 unique embedded Animations agree with USA IND. 37 of 2015 indexed Animations have no embedded witness here.
- ANIMATIO(1).ARC: 9f82204eff7d0842434db1880c81efd89944712acaeb065e9a72d4d72ab38c0f; only 161/1978 under USA offsets; 1975/1978 under alternate offsets. Same physical file size as USA is not sufficient.
- QUICKDAT.ARC and QUICKDAT(2).ARC: identical SHA256 0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb; 3364/3364 unique QuickData agree with USA IND and DATASETS.
- QUICKDAT(1).ARC and QUICKDAT(3).ARC: identical SHA256 1a18692e8161783758382e61ef693821837ac0ce9dbe6ee5f82546cddd7343db; only 994/3364 agree under USA offsets; 3352/3364 under alternate offsets.
The earlier hulk_usa_2026-11-21_original_archive_crosscheck.json used the alternate index despite its USA label. Its graphics-group results are not disproven by this comparison; that label is not region authentication for other groups.
PC DATASETS audit remains separate: 995 records, 31550 embedded entries; four QuickData keys have two distinct embedded SHA256 versions (1FBC5A9D, 81D8CF3E, 86B50B27, F6DFFFA8).

Reproduce the strict USA comparison using pc2008_mod/tools/audit_usa_dataset_family.py.
This proves the checked archive family, not every retail file or the contents of the user's currently installed game directory. No Windows gameplay test performed.

## UI follow-up
QuickData 481209DD (whose apparent size mismatch was due to the wrong IND) begins with the original GameCredits name: it is a credits record, not the QTE owner. The actual UI dataset 891542DA contains the four PressRepeatedly Objects/Models: 2FF25287 (A), 7C680903 (B), 59154F27 (X), DEB38464 (Y). Each 834-byte Xbox model has two explicit 68-byte material blocks, blinn1 and blinn21, two references per block:
- blinn1 A 1F3A12C6, B 36F2A634, X 24662286, Y 8A0EB317; blinn21 all 88E94895.
- Source Xbox LFXT descriptors are BC3, 256x64, one mip, four horizontal 64x64 cells. Actual decoded PC TXFL mash art is 64x32 (mouse/F) or 128x32 (Space), two horizontal frames. Mouse mash art is already present in HEORPCU1. F/Space mash art can be loaded from the owner's original PC archive; older banks only contain static F/Space art.
- Use source action binding at the original sampled button resource; expand two PC cells into four at normalized discrete frame times. Keep the distinct original ring and its UV/animation/constant owner unchanged. A static PC key art fallback is explicitly a fallback, not a claim of original animated art. QTE progress logic and visual ring behavior require a Windows test.
