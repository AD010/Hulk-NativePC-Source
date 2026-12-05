# BreakableData: scoped inactive UV equivalence for unreferenced collision materials (326 direct closures)

Continue from the pinned 273 candidate. Reused original PC/USA assets
and earlier private generation, no original archive extraction.
Remaining source inventory at start: 933 models; 556 rejected rendered
Metal surfaces, 506 rejected unreferenced collision surfaces, 130
models blocked only by collision materials. Exact wire+role/topology
witness and exact collision structural signature searches yielded no
new complete model. Do not repeat those scans.

Original PC HULK.EXE registration 00596e25..00596e4d instantiates
ELastGenCollisionShader (CRC eeda7df3), mode 0, type 0x81, LowOpaque
effect name. 005c6cd8 records type at +0c and mode at +10. Factory
vtable 007fba68 +30 -> generic updater 005d6b24; instance vtable
007fc2c0 +1c -> generic deserializer 005d77fb. Original executable
and four code intervals are SHA-pinned by the new selector.

In the original PC corpus 647 collision materials have no counted
textures; 369 and 261 instances have the two exact zero-extra-texture
53-byte tails used here, respectively. They differ only in the two
high bytes of UVScale.y at material +4c (1.0 vs 0.0), and the atlas
Y count byte at +6d (1 vs 0). Both have zero flags at +64 and +6e.
Original load 005d78dd reads the UV values and 005d791c reads the
atlas byte. 005d7b2f branches over UV scale/offset/scroll initialization
when +64 is zero; 005d7b98 skips its alternate initialization when
+6e is zero. Original update 005d6b3a skips atlas count consumption
when +6e is zero, 005d6c6d skips UV animation processing when +64 is
zero. This demonstrates the inactive differences in these original
parameter operations, NOT complete equivalence of all object state,
serialization, physics or gameplay. The native copy function still
copies the raw fields; do not claim byte-identical native instances.

New offline selector only resolves this exact two-body ambiguity:
fixed source collision class/body, both surfaces unreferenced by a
mesh, same name and all eight header words equal between original
PC/USA pairs, same seven-word key as previous collision header
selector, distinct original models, all admitted pair observations
must be one of the two exact native zero-texture bodies. Both bodies
must occur. Choose the existing observed A body (not a new fabricated
tail); reject every other route, conflicting class, extra texture,
active flag, and rendered surface. Preserve all eight target header
words and all original source archives. Scope is explicitly a legacy
PC compatibility candidate. Actual ambiguous key 0,0,ffffffff,0,1,
50117,0, with eleven distinct original model witnesses. 396 remaining
surfaces qualify, 100 complete models pass the independent material,
vertex recipe and collision footer gates; seven otherwise eligible
models remain rejected by layout. No general collision default.

Actual corpus replay twice gave byte-identical files and report.
100 models, 312 meshes, 40666 vertices, 89634 ordered indices,
100 collision blocks, 1866 primitives, 4320 collision vertices,
7164 offsets, 316 branches, 1478 leaves and 174 ranges. All new
native model records reparsed and checked for source headers, names,
texture routes, native vertex bytes, exact positions and ordered
indices, entire reversible collision footer. 818 original typed
QuickData records and all 326 corresponding native records roundtrip.
53 new direct dependency closures (52 appended QuickDatas, one
existing preserved c7305368). 492 records, 833 missing models remain.
Every preexisting Models and QuickDatas index entry, payload bytes
and archive payload prefix (excluding directory pointer) unchanged.
All unrelated groups unchanged. 20 unit tests passed, four new;
tested blobs 31403e2cc0454bfbdbcb6011b24895b3e7b2650c and
73800f894dec531f80fe78a131eb99a8ec765f07.

Additional independent footer census of all 933 formerly missing
models: 933/933 pass existing strict typed footer roundtrip; 860
collision blocks, 39973 primitives, 87216 collision vertices,
225832 offsets, 11997 branches, 46801 leaves, 2244 ranges.
This does not prove live collision behavior. Remaining primary
admission blockers are material and vertex declaration conversion.

Private outputs:
- MODELS.ARC 42404416 bytes SHA256 fc98bc6381f3ac24a22b4c8d19aa72ae5021bebf6f24afe0ded4bdddf0f9e852
- QUICKDAT.ARC 2769024 bytes SHA256 61f5deffddc2feca2e30c0189bc5fde00b699721d983a7e48bc98db34f6dc0fe
- index.ind 389584 bytes SHA256 88ec0a029e3b411dcc5309ea74ec2a91b8a4ced1bf82a39df9c0b1db980bb884
- report.json SHA256 7b3ac6155dba4d8eac5410adccab5b9fde8ebbe01c5a032c004d9fd5975cb5cf
- reproduce_326.py SHA256 673760be9fcac8b91614564251e4746d3cb395ab11c28400c0615eccf59336d5

No new owner bank, no direct-generation 13 pin changes, no Windows
build, installation approval, live gameplay or source shader parity,
no workflow/ZIP. The new 326 output is a separate private candidate;
do not mix it with pinned 273/OWN6. Canonical old staging CLI unchanged.
