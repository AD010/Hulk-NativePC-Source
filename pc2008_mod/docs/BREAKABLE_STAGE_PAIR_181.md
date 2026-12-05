# BreakableData continuation: 181/818 direct closures

Reused the pinned 180 candidate and the previously saved original
PC/USA model and QuickData corpus. No game archive extraction.
Original HULK.EXE SHA verified. Registration at 00596e25..00596e4d
identifies ELastGenCollisionShader (class eeda7df3), effect LowOpaque,
constructor 005c5eae with argument 0 and type 0x81. The same
registration function identifies ELastGenRigidShader / LowOpaque
and ELastGenEmissiveShader / LowEmissive. PC surface reader
005b37c5..005b3838 reads header word 3 into +1c via 00472f60,
separately from the material factory 005c6b82. Preserve every
header word; no inferred meaning for the separately read float.
Parallel mapped USA checkpoint provides ECollisionShader (5dba1685).
All 2217 USA collision-class bodies are exactly
000000010000000000000000. All 647 PC collision-class surfaces have
zero counted textures, but have 12 distinct native bodies, including
some extra texture references; none is referenced by a PC mesh.
Do not use this class as a rendered geometry substitute.

Full exact eight-word/body/name unreferenced-surface witness search
adds cp_bridge_001_destroyed. The companion unbroken model has the
same collision body and seven outer words, but a different separately
read float. Original typed QuickData 2a954150 references the two
Grand Central Bridge models c6125aff / 45aaedd7; both original PC
counterparts have the same exact native collision material body.
Of 67 source two-stage records whose two model IDs both have original
PC counterparts, two exact collision witness keys agree; no
conflicts observed for this filtered corpus. Only one target
surface qualifies for the new stage-sibling rule. The destroyed
stage has an exact full-header original paired witness. First-stage
source scalar remains unchanged. No rendered material/vertex rule
relaxed. This is an offline compatibility candidate, not proof
of all collision consumer semantics or actual game behavior.

Actual Python execution: all 818 source QuickData roundtrips;
2 new models (25a2c1cf, b8b66e5c), 8 meshes, 576 vertices, 990
indices, 2 collision blocks, 413 primitives, 678 collision vertices,
full original collision footer roundtrip, native model reparse and
vertex/index checks. Source record 5e331651 newly closes and exact
native QuickData appended. All 181 corresponding actual native
records roundtrip against final index. 637 records and 1096 unique
absent models remain. 2279 model IDs, 2400 QuickData IDs, 1746
Havok IDs. Previous payloads/offsets and unrelated groups preserved.

Private exact outputs:
- index.ind 383216 bytes SHA256 4329cf04b98d7010108501770ad2be1638b96655ac2633b19ceb8e13d4a81b6f
- MODELS.ARC 37509088 bytes SHA256 695591b897ff27df424d5259615a611ce2bee1b2e26cb8c388ff53b5642ea909
- QUICKDAT.ARC 2679904 bytes SHA256 dcc6223826ea19d4662b8dbd888214dd636ae95de77bbd0e0652aa652718cffe
The complete private replay was executed twice in fresh namespaces
and reproduced all output bytes and the report. New canonical helper
tested against actual saved corpus and four rejection cases (active
first, active second, conflicting witness, duplicate second surface).
No Windows build or live ASI/gameplay verification. No accepted
Category 10, NativePC or Release workflow changes.

Remaining declaration issue: 13 material-eligible missing models use
the PC collision class, which has no original PC mesh references.
Three other candidates appear convertible by ignoring original class
identity, but actual original witness sets include competing
declarations (32/52 and 48/64 bytes); these were rejected. No
generic recipe or guessed vertex constant admitted. The remaining
18 layout failures and 1078 material failures need new original
factory/vertex/render behavior evidence. Parallel source changes
through 48510a64e165 retained, including the full 48-byte
BuildingWithWindows declaration and MSVC compaction preflight.
