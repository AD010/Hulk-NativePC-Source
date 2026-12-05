# Native SM3 vertex-bank resource ownership and previous-world recovery

The existing ExecuteBoundPass required an externally created vertex-bank
texture even when all 256 logical registers were proven. It also uploaded
to that texture before checking device ownership. A failed scoped sampler
rollback could be forgotten by the second Restore call in the draw
transaction. Fixed the actual executor: validate all input bindings first,
create a private managed 256x1 A32B32G32R32F texture when required, validate
provided scratch texture ownership before writes, retain the resource through
driver state restoration, and preserve a failed rollback result.
The external scratch argument remains optional and must never be a game
asset. No dynamic register values are synthesized. The new private
allocation is draw-local, not a measured performance optimization.

Local GCC and Clang C++20 -O2 -Wall -Wextra -Werror UBSan
-fno-sanitize-recover=all compiled the actual Sm3PassBinding and
Sm3VertexBank headers with a deliberately limited mock D3D9 interface.
Each executed 1000 fixture iterations of the full executor: incomplete
register image, foreign device, automatic creation/upload/draw/restore,
and combined bind/rollback failure. Separate resource test also passed
1000 loop iterations including every sampler set failure, creation
failure and null successful creation. Not 2000 distinct hardware tests.
The fixture is not a Windows ABI or hardware model.
Tested header blobs 7b233063dbd53110dad7ee2922eb90d43813b582
and ec8e7e40b02fdc76e45ed26f53ba3176d9afd9d3.
No Win32 build or real-game validation in this pass.

## Original transform producer (new direct disassembly)
Reused the original PC EXE and checkpoint 04 mapped USA image; SHA pins
6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233
and aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
No original game archive extraction or regeneration.
PC 005c5f53..005c5f8c writes World via cache 888dd8 and writes PrevWorld
via 888ddc only if its second matrix argument is non-null. Both use
005a33cf -> 005a3368 (matrix transpose). USA 82642378..826423cc
does the same with cache 82e78648+88/+92, setter 825f6b88 ->
825f9628. Both setters write the same transposed 16 finite floats;
unwritten PrevWorld is not the current matrix, zero, or identity.
PC direct CALL scan finds 11 candidates, 10 pass null as the second
argument, 005d7f18 passes list entry+18 while entry+4 is World.
This is the EDecalShader specialized LowDecal factory (constructor
00596450, vtable 007fbc24, render slot +10 -> 005d7edd).
Its direct DrawIndexedPrimitive return 005d7fc6 is not the existing
six-site 005def78 route. No generic mesh ownership inferred.
PC producer SHA 45c283c1234116f113c889bd0037424a594d2b566cd5dc40bd9c8250324745f1;
transpose SHA be5c3248e2acd0e76a3ad5a8d64b172783e0746bcb49b2ea1541d7b8e8dfef4b;
USA producer SHA 35f1407cfcda77e423ee823019ce22c345f0d00d24aa0d202320ad2200d48fee.
Actual pinned MAT1 census: 19 source passes read PrevWorld slots24..27
at VS c21..24 and simultaneously slot59 (name CRC 79078a9a) at c25.
Three streak passes require slot60, two also slot52 and 67..68.
No authorization to copy stale previous-world state into these passes;
source slot59 producer and live source effect ownership remain unresolved.
No new source pass enabled. Parallel animation track-policy commit
3721739790866e3c07563ae1367f8d56f620672e and NativePC changes retained.
No workflow, archive, installation or ZIP change. Destruction count
181/818 remains last verified, not remeasured.
