# Scoped PunchoutMetal vertex declaration compatibility (334 closures unchanged)

Continue from the pinned 334 candidate, without changing generation 15
or OWN8. The original PC executable SHA is verified, as are the
original mesh loader 005da992..005daa3a, declaration loader
005d9f87..005da0bc and rigid factory registration 00596d4b..00596d62.
The mesh loader passes stream alone to the declaration reader, then
reads vertex/index counts, allocates count*stride bytes and reads the
vertex buffer; material class is not an input to this routine.

The source class 09c92d4f EPunchoutMetalShader has a rigid 32-byte
declaration 0200000c10060010100300142e05001c00050100. The actual
original paired PC models use bb1a407d ELastGenRigidShader, mode7,
LowOpaque. All 50 target-class meshes in 16 independent common model
IDs that contain this source class/declaration use the identical
48-byte native declaration 0200000c0403001003050020030501 and
four authored 1.0 UV1 lanes. Same-name source/native material
route evidence includes five exact texture-slot route observations.
There is no exact topology witness between these two classes;
the lane encoding is established independently by exact
same-declaration/position/index witnesses from Metal (13 meshes,
5 models) and Plastic (4 meshes, 2 models). Both independent
codec families agree exactly: position words copied with endian
conversion, packed normal reversed, UV0 half to float, UV1 ones.
Other classes with conflicting layouts are not used. The new
selector requires the already independently admitted exact
material route, source class/declaration/stride, no palette,
all relevant native model witnesses agreeing and at least two
models per codec family. It rejects disagreements and unknown
routes; no new material substitution is selected. This is a
legacy compatibility inference, not a claim of exact authored
PC topology or original Xbox shader equivalence.

Actual two full replays from saved archives identical, three new
models (548663cd vendor, 61edbdb8 Times Square trashcan,
be456c6f lower-class trashcan), 3 meshes, 2666 vertices, 5724
indices, 3 collision blocks, 18 primitives, 72 collision vertices.
Original header words, material IDs, ordered positions/indices,
converted bytes and reversible footer checked. Prior payloads
and offsets untouched. All 38 breakable tests passed (five new).
Remaining missing model count 819 -> 816. Each of these three
QD records also needs one additional missing destroyed model:
d4df0249 -> 56c92bd2; 33784573 -> 7693c5bf;
634fef43 -> 6efb2a19. 334/818 closures, 484 remaining unchanged.

Two remaining layout-only storefront signs 1eb3ebc7/f58450c4
not admitted. Exact original LowEmissive MainVS SHA256
12d41255064daef67ca5e571ff744fbf6806b428a730b20acf42e9357b7e3721
declares NORMAL0 in v2 and immediately reads it in MAD instruction
04000004 80070000 90e40002 a0000001 a0550001.
Original source sign declarations have no normal. Existing
short/medium original PC sign meshes have differently quantized
packed normals, and target geometry has both +/-X face normals.
Do not synthesize a guessed normal or call the 32-byte native
declaration equivalent. Eight exact material family/role/name/
header variants including incompatible observations yielded no
new model. The authentic USA TEXTURES.ARC is now present again
(351883360 bytes, SHA256 fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e);
no new texture alias or material mapping inferred.

Private new candidate:
- MODELS.ARC 42924032 bytes SHA256 da515512ca8e6ae129040e57619e182a0b86eb4a754348d6221e910d5cd1910a
- index.ind 389968 bytes SHA256 c72bdc3f37131f0d8e73e7550f3128e3b411d291e4d575447a2130f22e14c853
- QUICKDAT.ARC unchanged from 334
- report.json SHA256 0664c5bbf7aeeb0ceac5a673ca985f6e919ea88feaed07369b07dd60f03aa5c1
- reproduce_334_layout.py SHA256 04d32053b3d93cecfc1aedb02a1835fbdf792d045d1c344439795e028ac20b1b
Tested helper/test Git blobs 5417559eb9c4f9b13144c91ea0bc5308a1d4f995
and 3a3fa444d83552c2815fe664514c66b2bdd9b472.
No new owner bank, no generation 15 pin change, no Win32 build,
installation approval, live shader or physics proof, workflow or ZIP.
