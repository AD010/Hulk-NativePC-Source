# BreakableData: exact paired collision headers, 258 direct closures

Continue from the pinned 231 candidate, source 5449e4db11bf. Existing
original PC/USA archives and HULK.EXE verified; no re-extraction.
New inventory: 998 missing models; 690 rejected unreferenced collision
surfaces; 195 models whose only material rejection was this collision
class. Among 129 original paired, same-name, unreferenced collision
surfaces with expressible texture routes, 37 have all eight outer
header words identical. The 92 changed-header pairs are not equivalent
serialization witnesses. Two different PC zero-texture bodies occur
in the broad original paired corpus (45 and 84). Do not choose either
as a universal default.

The new collision header helper requires exact fixed USA collision
class/body and no counted texture or tail, both original surfaces
unreferenced by a mesh, same name and all eight source/native outer
words equal. Collect exact seven-word key, omitting only the separately
read word 3 (original PC 005b37e3..005b37e8); retain every target word
unchanged during serialization. Require at least two distinct original
model IDs and one identical PC collision-class zero-texture route across
all qualifying pairs. Contradictory exact-header observations veto.
Target name can differ; do not claim unused surface semantics fully
recovered. In the actual 38 admitted models, each newly refined surface
has five distinct original model witnesses. Exact full eight-word
target key admitted no additional models; seven-word key is an
offline compatibility candidate, not exact Xbox physics parity.

Actual full generation twice reproduced byte-identical output files
and report. 38 new models, 217 meshes, 14082 vertices, 25950 ordered
indices, 38 collision blocks, 1301 primitives, 2894 collision vertices,
8696 offsets, 499 branches, 1750 leaves, 109 ranges. Every model
reparsed, source outer header, texture route, positions, index order,
native vertex bytes and collision footer roundtrip verified. All 818
source typed QuickData records and 258 corresponding native records
roundtripped. 27 new source direct dependency closures, 20 new
QuickData, seven preserved existing records. 560 records and 960
unique absent models remain. Existing record bytes/offsets and
unrelated groups unchanged.

12 unit tests (4 new) passed; tested Git blobs
6f8c6626353bfbeb1853bd683498f415e20affdd and
b49a94c92ea3a09e20de2dbf9fa7f7cbb34a8735.

Private outputs:
- MODELS.ARC 39601984 bytes SHA256 e1c1191f4e4a220bda44fb61867a542348945771f88a3a665dec6902bb19e308
- QUICKDAT.ARC 2724672 bytes SHA256 3d55930d4857909e38cf96869d6272b828b4fb5c2d82868f16fb99284f022e47
- index.ind 386480 bytes SHA256 d72216c431733360ad1c99a4095ef064f9d5733d3dc400eddfbd0b32130bfb4c
- report.json SHA256 a163aca4b0ae5c4a4641eb62b969ec8e06a74433705c6aa4d2e4b387946246af
- reproduce_258.py SHA256 69b5668111785f1ba94ca435377276492f81b6c5d7cb02811690f4233f2364e4

No Windows build, game validation, new owner bank, default installation,
workflow or ZIP. Old canonical Category 8/9 CLI unchanged. Parallel
NativePC and checkpoint17 animation work retained. Remaining Metal
and Plastic materials, specialized shaders, collision consumers and
declarations need recovered semantics rather than more relaxed templates.
