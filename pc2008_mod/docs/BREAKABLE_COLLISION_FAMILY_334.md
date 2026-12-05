# Collision source factory family (334 direct closures)

Continuation from the exact 329 private candidate. Original archives
and the previous mapped USA image reused, no new source extraction.
The original USA constructor 825dd628..825dd67c passes class
ECollisionShader (8206657c), effect Collision (82066590), mask 0,
type 0x81, to common constructor 82642210, then installs its own
factory vtable 82066544. Exact executable and both code intervals
authenticated. PC ELastGenCollisionShader is a different original
factory, mode 0, type 0x81, LowOpaque, previously authenticated.
Original PC surface header and material factory are separate reads.
The two exact native zero-texture bodies have the previously
verified inactive UV parameter differences.

New scope: fixed original source collision body and class, exact
seven-word key prefix (0,0,ffffffff,0,1); both original pair surfaces
must be unreferenced by a mesh, same name, and their outer header
differences restricted to 3/6/7. All 123 original independent
unrendered model witnesses qualify: 80 A body, 43 B body. The 29
same-name PC rendered counterparts give seven globally vetoed names
within this header family. The six incompatible original unrendered
pairs elsewhere have source word2 fffffff0 and are excluded.
Require at least two independent models per exact native body;
every incompatible original unrendered observation vetoes.
Target must be unreferenced and have a collision designation in
its name, not one of the rendered names. Select actual observed
A body. Preserve all eight original TARGET header words, not
the native witness header. This is an explicitly bounded
offline legacy compatibility rule, not proof of runtime physics
equivalence or high-resolution shader equivalence.

Six complete additional models: p_city_wallhydrantc_destroyed,
p_city_wallelectricboxb_destroyed, p_city_lawntable_unbroken,
p_city_wallelectricboxc_destroyed, p_city_windowacunita_destroyed,
p_city_wallhydrantb_destroyed. 8 meshes, 1353 vertices, 3570
indices, 6 collision blocks, 60 primitives, 192 collision vertices.
Five newly closed source QDs 444c864e,748ec6c4,b891ee43,bfd21561,f4215f8c.
All 818 original typed records roundtrip, all 334 corresponding
native records reparse and roundtrip. Every old entry, payload
prefix and offset preserved. Two full replay outputs identical.
33 unit tests passed; new four tests check independent consensus,
scope, invalid data and original binary authentication.

Verified actual original texture archives SHA256 PC
a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c
and USA fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e.
Missing Metal texture 58068c7b is damage_tile_001_ds; PC alternate
398290fe is damage_concrete_edge_d. USA 817ff356 is damage_tile_001_n;
849e1a18/4fd46d94 are system_white/system_black. The first two
names are different original artwork records, NOT established
aliases. No substitute texture or new Metal route enabled.
Parallel work reviewed, no new verified Metal/Plastic equivalence.
Remaining 484 QD records, 819 missing model IDs; Metal and vertex
declaration constraints remain. No new owner bank, generation14
pins unchanged, no installation or Windows/gameplay verification.

Private outputs:
MODELS.ARC 42781632 SHA256 2567ad93309f4e42b85ecb3c8d4092a1d56baa16f1fee0afe3831a5caf6d89d9
QUICKDAT.ARC 2773600 SHA256 10794981a53324b2ddea093f8c43d11c63eeedc372ce159351d34eedd73356b2
index.ind 389920 SHA256 f652309de15f7c91b731f56443625a8d06e48cd536220406e6240d3e9ea56088
report.json SHA256 e56e621a8d1c2790340cb835b48b7fa9ca4d8dacc514a389b9506841f8c766db
reproduce_334.py SHA256 890c0ed1d64f727e55fbcc2ca5b39754ccaee05a7392db662ac3175654d074c9
Tested helper/test blobs e09b7f488024e395b06a0af68123a7cb95f5b6ee
and f17522d5687e4a0df53cdf7f0862ba72c0305efb.
