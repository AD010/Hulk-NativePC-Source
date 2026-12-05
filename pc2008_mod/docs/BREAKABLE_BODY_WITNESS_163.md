# BreakableData continuation: 162 -> 163 direct closures

The original PC executable was independently disassembled again.
The surface reader 005b37c5..005b3838 consumes the eight outer words into
the surface object; the call to 005c6b82 receives the stream only.
005c6b82 reads body extent, material key and class ID, then resolves
and calls the registered factory. The outer surface fields are not
the factory arguments. This justifies a broader *offline PC compatibility
candidate* search using exact nontexture body bytes rather than the
outer header as part of the material body identity. It does not prove
equivalent rendering, culling or semantic meaning of every outer field.
All eight source words remain unchanged in the generated model; native
material body, texture slot selection (including the additional slot),
scalar bits, class and vertex layout must still be witnessed by original
PC/Xbox model pairs. The original authored source shader/material bank
is not replaced. No new guessed constants, empty models, or model aliases.

Actual real-corpus test using independent local adaptations of the
existing typed model/mesh/collision/QuickData and ARC codecs: authenticated
original PC and USA indexes/models/metadata/QuickData; all 818 original
source BreakableData records decoded and byte-roundtripped. Of 1154 absent
models, 12 have unique body routes and exact vertex recipes; every output
was independently read back. 66 meshes, 4429 vertices, 8403 ordered
indices; 11 collision blocks, 2210 primitives, 4277 collision vertices,
13046 offsets, 719 branches, 2709 leaves, 64 ranges. Full collision footer
byte roundtrip for all 12. All new source positions and ordered index
bytes match the converted geometry. 2 models have exact complete source
material bodies shared with the original witness; the larger group also
requires the uniquely witnessed texture-ID slot routing. Prior rigid
geometry recipes (67 validated pairs, 10 layout/class keys) reused.

Both 355d4f3e and e4a54bdf now satisfy the formerly blocked source record
6452f01b (p_mis_building_ruin_apollod_data). One new exact native QuickData
appended. All 163 corresponding actual native records decoded and
roundtripped using the final native index. Remaining 655 source records
and 1142 unique model IDs. Direct closure only; no transitive/runtime claim.

The new index builds on the private 20-Havok-alias candidate from
02e7fad56998, so the previous 1746 Havok entries and all existing
QuickData payloads/offsets remain intact. It is not Category 10.
Models 2233, QuickDatas 2382. No old model/QuickData ID overwritten.
Output (private, saved separately):
- index.ind 382192 bytes SHA256 292e85c570966764b9d503137aeca65c3b84962d38b31f9771ea0fdfec60f63f
- MODELS.ARC 36658432 bytes SHA256 3274d575cbc96e32c6744456c6551a27ee56cb8c6ca8c1580b94f86dcc5eca34
- QUICKDAT.ARC 2668864 bytes SHA256 0630bed4963088ecb2044e637e60d7ae386541644ec3801ef1cbaa6c1574703a

The committed builder uses existing canonical helpers and exact output
pins; full CLI in a checkout has not been executed. Local corpus generation
used separately adapted existing functions, not a fresh full checkout.
All four saved files uploaded to owner Library, private resume records
their locators. No new ASI, workflow changes, or gameplay validation.
