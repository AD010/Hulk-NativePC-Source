# Original PC live global float provenance

Pinned originals: PC index SHA256 3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a,
USA index ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d,
PC SHADEREF 6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396,
USA SHADEREF c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd.
All 36 PC and 233 USA global descriptors have the same parameter-name
and encoded-slot arrays (42 parameters, 83 slots). PC runtime normalized
schema SHA c338f01348e89dbceb569f47382e3442d98579043c730e3234455e185dc06b2d.
Reparsed exact original effect tails, including group ID, per-pass run
tables, and all default group extents. 98 PC passes / 419 ordinary runs;
2597 USA passes / 26700 ordinary runs. PC group 0 float union is only
16 slots: 0,1,3..14,30,31. Xbox group 0 consumes 29 distinct float slots;
528 passes use at least one slot outside the observed PC union. The
other 2069 passes are not necessarily compatible: material, light,
geometry, render target and special constant requirements remain.
PC group 0 has no sampler or boolean runs; USA has both. These are
consumer observations, not proof that other slot producers do not exist.

Original 005a3e05 uses the slot*16 address and calls 005deb59 for VS
float constants and 005debb2 for PS; actual x86 code verified. The two
26-byte wrappers call D3D9 vtable +178h/+1b4h respectively. Live path
now pins these three functions, reads current original PC routes,
compares actual D3D9 float constant bits against the typed global
block, rejects overlaps and instability, and marks only witnessed
slots valid. Existing ExecuteFromOriginalGlobal requires this live
witness and full source global float coverage. No Xbox-only dynamic
light, CSM, skinning or postprocess parameters are synthesized.
The raw reader remains available as typed memory observation, not
evidence of source pass compatibility.

GCC and Clang strict C++20 with UBSan each passed the actual 98-pass
original route corpus, 419 routes, 210 group-0 float runs, 732 per-
register mismatch rejections and standalone malformed/overlap tests.
The GPU callback was simulated; no real D3D9 or Windows execution
claimed. Tested portable source blobs 273bae6fd6b977fcc21e63cc12ada14473d264f4
and dd9aae8a0a328dcc5b853d735b29d1f5820d96e5. Private derived fixture
pc_routes.bin SHA256 ff6a4fe22291aae4dab11a453e4c558ea6f7b7ac1fae484bcb3c1956b178bbd1.
No new resource conversion, destruction closure remains 181/818.
No new source pass activated. No Release workflow change.
