# Split surface header/material factory witness (329 direct closures)

Continuation from the exact private 326 UV2 candidate, not the pinned
generation 14 index. Original PC/USA assets reused, no re-extraction.

Original HULK.EXE surface reader 005b37c5..005b3838 reads eight outer
fields separately (+10,+14,+18,+1c,+20,+28,+2c,+30), hashes the name
into +24, then calls 005c6b82 with the stream alone. Factory reader
005c6b82..005c6c4c reads three u32 words (length, checksum, class),
looks up class at 005c6bd8 and invokes the factory virtual +18 with
the stream. Neither routine passes the outer header as a factory
argument. This demonstrates separate material serialization/dispatch,
not equivalent physics semantics for different surface flags.
SHA256 of the two exact code intervals:
0056b6bce45d156330085b00e29d1282992af50ffdd513a570862f92de5e2cc5
b2b8df254c8393a5ce99971043a8c66cb445ace66aa3c62bfbb9a8cb7b5b9888

164 same-name original fixed source collision class pairs were
observed: 135 unreferenced in both original versions, 29 rendered in
PC but unreferenced in USA. 129 of the 135 unreferenced pairs have
the exact two previously demonstrated inactive-UV native bodies;
six do not. Do NOT infer a universal material or header transform.

The new scoped selector authenticates the original executable, the
two code intervals and the existing inactive UV code. Require fixed
source class/body, exact seven-word source key (word3 separately
read), source and PC witness surface name equal, unreferenced on
both sides, at least two distinct original model IDs, all paired
native headers differing ONLY in word3/6, a common native word6,
at least one actual word6 change, and only the two previously
proven inactive-UV bodies. Same-name rendered counterpart vetoes
that target name. All incompatible unreferenced observations veto.
Select an actual observed native body. Preserve all eight TARGET
source header words; never transfer or normalize physical flags.
This is a candidate for legacy PC material compatibility, not
runtime physics or shader equivalence.

Three additional models (3 direct closures):
013968ce p_mis_mindcontroltower_damagedb
432304c0 debrispile_pillars_filler_b (also uses prior UV2 layout)
a3781dcc p_city_park_chesstable_unbroken.
Newly closed QDs 416bf53f,74469edf,7c821036; 74469edf existed,
other two appended. 4 meshes, 651 vertices, 1272 ordered indices,
3 collision blocks, 163 primitives, 376 collision vertices, 722
offsets, 35 branches, 139 leaves and 4 ranges. All new native
records reparsed with original header, texture IDs, vertex bytes,
positions, indices and full reversible footer checks. All 818
source typed QDs and 329 corresponding native QDs roundtrip.
Two full actual replays produced byte-identical output/report.
All preexisting index entries, record bytes/offsets and archive
payload prefixes preserved. Unrelated index groups unchanged.
29 unit tests passed, including four new rejection/consensus tests.
Tested Git blobs:
7dbf9bf68f3bedd3cb7eaeb3244875f6f78bfdb7
2be39aefd3f837075c25655c91f2fe6c3ba0e1ff.

Other actual scans: exact complete topology matching without
surface-name constraint yielded no additional complete models in
three key variants. Five Metal texture-family keys, including
exact source texture tuple, source diffuse ID, RGB and declaration
role, with all witnesses requiring the original same native diffuse
route and multiple distinct authored tails, yielded zero. Do not
repeat those scans or invent the missing Metal texture alias.
Remaining 489 records and 825 missing model IDs. Original
326 UV2 five-model candidate preserved in new output.

Private output:
- MODELS.ARC 42701920 bytes SHA256 abebeb729c5daa8f7fecd3bcedc46f8ef0efa611df001cc99914c6893d19c9a5
- QUICKDAT.ARC 2770272 bytes SHA256 8438c40f27c44965233af611f2cfb2520ec154de1c248cf74be8e130f372b99c
- index.ind 389744 bytes SHA256 830adf93d096b2a9df65ac402a670b9c6b627620d62bf2d49188beeb7313979d
- report.json SHA256 a658102148643bee8ac4b6079930aead49f0909e583e2816bad34f5ded8f4100
- reproduce_329.py SHA256 01ddc384b6e6847b28cf92a12c31c5c461f5b637064fd045db523f9624176fba

No new owner bank, direct-generation 14 pins unchanged, no full
Windows build, gameplay proof, workflow change or ZIP. Do not
mix these private archives with generation 14/OWN7.
