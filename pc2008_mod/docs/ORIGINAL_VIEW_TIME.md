# Original view Time: partial global source lane

Original PC 005c338a..005c33a1 reads view+1c0 and calls 005a34d1,
which writes only float lane x. USA 82634d3c..82634d4c reads the
same offset and calls 825f6ca8, which writes one float only.
Actual all 36 PC and 233 USA ShaderEffects identify Time CRC cfa6377b
and encoding 10020411 (slot 17). Original PC lookup code
005c3608..005c3625 writes cache 888de0. Original setter, producer
and lookup code authenticated before requesting the CPU scalar.
Two snapshots and exact cache values must agree; no guarantee
of active view identity. The raw tail lanes are deliberately not
marked valid. NativeBank's existing partial-float bytecode read
proof now accepts this exact global scalar route as well as authored
material prefixes. Actual physical reads of unknown lanes or relative
addressing reject the pass; vertex bank texture partial route remains
rejected. No new source Draw admitted or gameplay test.

Real HSM3MAT1 (SHA d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92):
2597 passes / 27132 runs, 115 Time routes (105 VS, 10 PS),
107 distinct passes. On hypothetical union of prior global slots,
129 passes lack a source float; with scalar Time route 22 remain.
This is conditional static coverage, not validated execution or
proof that the compiled shader actually consumes only x. Other
remaining global slots: 24..27,59 (19 passes),60 (3),52 and 67..68 (2).
Original fog setter also writes only 3 lanes (USA 825f6c18,
PC 005a3445). USA view FogParams is 50000,1,1; PC uses
view+1f0/+1f8/+1fc. Source fog color writes three lanes, not four.
Do not assume unwritten lanes or full light/CSM semantics.

Actual GCC and Clang strict C++20 UBSan compiled and ran the new
helper/test on the pinned full MAT1 corpus, both passed all 2597
pass checks, all 115 routes, malformed scalar/identity/route checks.
Local Git blobs 37eae2b00826ac68ce360cbf631448e86620e1b4 and
521f75ec6a6d954d00b6da76e49ed0133f440395.
Windows-specific NativeBank integration not compiled or live tested.
No archive modification, new destruction closure (181/818 unchanged),
new shader activation, or workflow changes. Parallel checkpoint 12
and later animation interval regressions preserved.
