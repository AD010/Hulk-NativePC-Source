# Original PC city-block LOD/residency adjustment (2026-12-01)

Reopened the actual owner's private HULK.EXE, SHA256
6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233.
Disassembly of EICityBlock's update at 00492FE0 identifies the
uppercase CRC32 LODDISTANCE (E499ED46), read at 0049300B through the
native property getter 005850E8 (ECX this, two stack arguments,
AL bool result, RET 8). The caller initializes the output to 50.0
and uses the float even when the property is absent. It expands
the city-block bounds by 1.5 or 2 times the distance depending
on its existing state, tests the point against the expanded bounds
and calls the original residency transitions. Those transitions
and original model/stream ownership are untouched.

The ASI changes only the returned local float at that call site.
The verified original opcode is unchanged; the aligned rel32
operand is exchanged at startup, with exact context/getter checks
and ASI lifetime pinning. No globally shared property hook or
patch to the game on disk. ExperimentalCityLodDistanceScale accepts
1.0..2.0; default 1.0, experimental Hor+ profile 1.5.
No claim of higher world detail, no new meshes, no change to
Havok or shadows. Increased residency may cost memory/performance.
Actual pinned executable signature and threshold checks passed;
portable policy regression ran with ASan/UBSan (14 assertions).
The entire Windows ASI and in-game output still require validation.
