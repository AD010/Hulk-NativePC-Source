# BreakableData: rendered-role material witnesses, 207 direct closures

Continue from the exact 181 candidate. Original source and existing PC
archives were hash-verified; no game archive extraction or replacement
of previous payloads. All 818 typed source QuickData records were
roundtripped. New rule separates surfaces actually referenced by a mesh
from unreferenced surfaces before selecting a legacy PC material route.
Require the original PC/USA pair to have the same material name, both
rendered roles, seven equal outer words, and an exact source family
(class, seven words, body prefix, texture count and scalar tail) with
the exact set of source vertex declarations, strides and palette flags.
At least two distinct original model IDs must agree on one native route.
A native collision class is not admitted as rendered geometry.
Original PC 005b37e3..005b37e8 reads outer word 3 separately into
surface+1c, and 005b3833 invokes 005c6b82 with only the stream. The
serializer always preserves all eight original source header words.
Existing independent native layout recipe and footer gates unchanged.
No inference that legacy PC material is equivalent to full Xbox SM3.

Actual original-corpus replay: 74 new models, 187 meshes, 21382
vertices, 44343 ordered indices, 66 collision blocks, 898 collision
primitives, 2046 collision vertices. All new native models reparsed;
source material header, referenced texture identity, geometry positions,
index order, converted vertex bytes and full collision footer checked.
26 new direct closures: 24 appended QuickData and two existing native
QuickData retained. All 207 corresponding actual native records
roundtripped against the new index. 611 records and 1022 unique absent
models remain. Original record offsets and payload prefixes unchanged.
All unrelated index groups unchanged.

Exact private outputs:
- MODELS.ARC 38719744 bytes SHA256 9ab91e0c9fe3aaa401fe71b5ab82c43151de86fa1726411fd4b6b1bc1e124371
- QUICKDAT.ARC 2696288 bytes SHA256 10228ec9951d92bd654e51fce1f68586af902efdbf979405fd11cbfb75bcd298
- index.ind 384784 bytes SHA256 f472cdb44a177c02ad8ca01587b4afcf891e81899e383879a6c5b5ec6ec05f01
- report.json SHA256 a10578da972f71d2d39f87ceedad7e0fd2537a69f3970d5f2eb64e0810dabf3d

Two actual full generation passes produced identical output bytes and
report. The clean private reproduce_207.py imports the existing verified
reproduce_181.py parser definitions and the new helper; its SHA256 is
62443b10c5e4e58e50d76d666e01357a668a49e85c6f818ededb51bad1bed3b3.
Four new unit tests passed. Tested helper and test Git blobs:
a0c0fc64aa78640fe897119ec33398ab74602aed and
382c1d621e4b043bb0926611383396052a6f537a.
The original canonical Category 8/9 CLI remains unchanged; the tested
new generation is produced by the private replay, not an untested
canonical staging CLI. A stricter per-surface exact topology witness
variant admitted zero additional models; the chosen role witness is
independent from geometry recipe proof, not a source material parity
test. No Win32 build, gameplay validation, new owner bank or installation
admission. No changes to accepted generation 10/11, workflow or ZIP.
Original model, material and source geometry banks are preserved.
