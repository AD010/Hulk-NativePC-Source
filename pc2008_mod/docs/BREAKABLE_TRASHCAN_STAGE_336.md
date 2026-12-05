# Two-stage trashcan material witness and generation 16 index-read fix

Continue from the exact private 334 Punchout layout candidate. No
source archive extraction. Original typed PC/USA QD schemas and all
818 USA records already authenticated and roundtripped. Exact source
Central Park trashcan QD 3d22ee26 has two ordered Stage+44 model IDs
efff6870 (intact) and e3a29de8 (destroyed), identical Stage+48 Havok
IDs. Original PC QD occupies its original index extent (608696,504),
SHA256 ebeb7eb88af08eec81da5d5ada43cc634aa1ae7e963d60f7038478baacf3bc70,
and contains these same ordered stages. PC QD is NOT identical to
the converted source QD and is not presented as equivalent.

The two actual original USA active surfaces use EPunchoutMetalShader,
identical five texture IDs, header words except the separately
serialized float, identical rigid 32-byte layout, RGB 1/1/1;
numeric transition 25/1 -> 1/0. Both actual original PC active
surfaces use exact same serialized ELastGenRigidShader body,
one texture from source slot0, no extra texture, exact 48-byte
layout. Source and PC surface names match within both original
model pairs. This establishes a limited legacy PC projection,
not identical source shader output. Do not discard source authored
parameters or infer a generalized Metal substitute.

New rule requires exact original reference pair and pinned PC QD,
single rendered surface each stage, identical typed source Data
scalar signature and Stage scalar prefixes, matching trashcan
model name stem/stage suffix, exact source class/header/descriptor/
numeric transition, unique unchanged five source texture IDs,
matching original PC route and exact same native material body
across the reference pair, and independently admitted target intact
native material with same route and source ID. All other surfaces
must still pass the previous material/layout/geometry/footer gates.
All target source header words preserved, original WIR2 unchanged.
One original intact/destroyed pair is the explicit narrow basis,
not multiple independent pairs or actual game shader parity.

Actual full scan of 11 original paired stage observations in 9
material/role/stage groups yielded two new eligible models only:
7693c5bf p_city_trashcan_time_squarea_destroyed and
6efb2a19 p_city_trashcan_lowerclassa_destroyed.
Source QDs 33784573 and 634fef43 now directly closed. Vendor
56c92bd2 is excluded because its stage type differs. Exact model
duplicate-body search on all 816 previously missing models yielded
zero. No broad material equivalence claimed.

Two full actual replays byte-identical. 2 new models, 3 meshes,
312 vertices, 792 ordered indices, 2 collision blocks, 12
primitives, 48 collision vertices. All 818 source QDs and all
336 corresponding native QDs roundtrip; two QDs appended. Prior
entries, offsets, payload prefixes and unrelated groups unchanged.
44 breakable tests passed (6 new). 336/818 direct closures,
482 records and 814 missing models remain.

OWN9 generated twice from authenticated original source model,
WIR2/GIX1 and native model archives, identical outputs:
1762 mesh matches (1756 prior unchanged +6 rigid PunchoutMetal
09c92d4f, native bb1a407d) across five new models (including the
prior three layout-only conversions). 654 models, 715 surfaces,
1738 rigid, 24 palette-bearing, 11 source classes. Exact positions,
ordered indices, palette, material key/class and original source
digest verified. GCC and Clang C++20 strict warnings UBSan test
passed, each of 1762 corrupted source material keys rejected.
320 draw mode cases per compiler. Three Python selector tests pass.

IMPORTANT independent loader defect: Sm3WorldTextureArchive::OpenPaths
passed constant max 383216 to ReadPrivate(index.ind); ReadPrivate
rejects before allocation when file size > max. All direct
generations 12 through 15 have larger authenticated indices, so
that path could not open them. Now derive a bounded size from
SelectOwnerGeneration (exact direct generation, max of permitted
redirected 8/9/10); reject unknown generation before read. The
texture selector uses the same owner table, removing duplicate
index identities. Exact index size/hash still verified after read.
360 mode/generation tests per GCC and Clang, two invalid identities
per combination; old 383216 cutoff explicitly regression-tested.
Generation16 added to direct capture-only selection and staging,
OWN9 exact pins, no fallback. All direct >=11 replacement denied.

Actual independent overlay validation for generations 11..16:
18 changed ARC directory checks, 12 owner bank hash checks,
23 index groups unchanged from Category10, all original PC IDs
retained, same twelve prior Havok alias records, 21 writes/20
pairs. New census 2561 Models/2544 QuickDatas/1746 Havoks.
No new alias rewrite or changes to texture data. Full staging CLI
and Windows hooks not compiled/executed in this pass. No actual
game Draw or physics proof, installation approval, workflow or ZIP.

Private files:
MODELS.ARC 42942688 SHA256 32d03f5f6aaa6da922eea1dd91c46d98016ddba582191756911c38e36e226c96
QUICKDAT.ARC 2774912 SHA256 de33a444b5bee5da88b866ad8d7a83aafdd96e832f222af0cb0b34ce96e2fab1
index.ind 390032 SHA256 a6eb9467c92752b68c882b5ae2106b120cae45b9bf58b05a926e1b076d147bdb
HSM3OWN9.bin 98688 SHA256 fbd0156b0020c2ba9fa9eb76da5342c463c35503290bc247514e4b3ba2526dfa
