# BreakableData candidate: 175 -> 180 direct closures

Retain prior Category 10 and all subsequent candidates. Reused actual
saved original PC and USA assets, pinned 175-generation index, model and
QuickData, and all 818 source roundtrips. No original archive extraction.

New offline rule: an ambiguous material may be refined only when its
complete source body (including texture IDs and numeric bits) and name
have a unique original paired witness with neither source nor PC surface
ordinal referenced by any mesh, and there is no observed mesh-referenced
witness for that exact source body/name. The target ordinal must likewise
not be referenced by any mesh. Existing strict active material/vertex
recipes remain unchanged. Keep all eight source outer words, preserve
source texture identity for native used slots and reparse native output.
This does not imply that an unreferenced surface has no collision or
other consumer; actual game loading and shader parity remain unproven.

Real original corpus: 1197 common model IDs, 28 exact unreferenced
body/name witness keys. New helper's tables and choices compared to
independent reference on all 2839 material surfaces in 1109 missing
models; all equal. Synthetic active-surface and conflicting used-witness
rejection checks passed. The exact full private replay was executed
in a fresh Python namespace and reproduced all three outputs and the
report exactly. Initial replay had an extraneous diagnostic referencing
an absent variable; removed before final replay and upload.
11 new models, 45 meshes, 3933 vertices, 8709 indices; 11 original collision
blocks, 662 primitives, 1281 collision vertices. All emitted records
reparsed, vertex bytes checked, original positions and ordered indices
preserved, full collision footer roundtrip. New native QuickData records:
02883aaf, 4f409ba4, 8014a49a, 8ba3dfb8, c9d4e90a.
All 180 corresponding actual native QuickData decoded and roundtripped
with final index. 638 source records and 1098 distinct missing model IDs
remain. 2277 model IDs, 2399 QuickData IDs, 1746 Havok IDs. All previous
records, offsets, Havok aliases and unrelated index groups unchanged.
The original 16 material-eligible models without verified declarations
remain blocked; no cross-class format guesses were admitted.

Exact candidate SHA256:
- index.ind 383168 bytes: 8ea8ea59d70e70cc2f8da888f7be6e3047aaa04ba0c606a04257f23067c5b3c3
- MODELS.ARC 37434848 bytes: d4904236d34f8fbd37e7d6f4f2a922009b26c3487c4583b793bbe3a7c02d78ca
- QUICKDAT.ARC 2679104 bytes: 430488fb3a4c86e9b84ca9c5e0993979fbf68914eadad366e7b0071d1fb2a1d3

The canonical new route helper was tested locally against the actual
corpus through the saved parser. The standalone full reproducer and
all three binaries and report are private owner Library files, see
private continuation checkpoint. No changes to accepted Category 10,
manual Release workflow, NativePC or ASI runtime. Parallel commits
through 48510a64e165 include the complete 48-byte BuildingWithWindows
declaration regression. This is not automatically applicable to PC
material routes. Run 345 failed at NativePC Vulkan visual smoke test,
PC ASI job skipped; Run 346 was in progress at the checked snapshot.
No new Windows game or ASI proof.
