# Original PC/USA bone matrix upload and palette order

Continuation from source 5a9819d7626b664c5b8b03da578f1ca6671a29df.
No archive extraction or resource generation changes.

Original USA generic draw 82642a88: item+8 matrix pointer, byte count
at item+32; 82642b34 calls 825f6f28 with wrapper, factory+0xa8
cached BoneMats encoding, matrix pointer, offset zero, count.
825f6f28 addresses wrapper+8 + ((encoded & 0x3ff)+first*4)*16,
calls 825f9590 to copy each 64-byte matrix in existing row order.
PC 005c5f90 invokes 005a35b8 -> 005a3301, same addressing and row
copy. This is not the separate World transpose routine.
PC 005da992 mesh loader reads u16 palette count then count*2 bytes
into tagged array at mesh+0x18 (count +0x1c, capacity +0x20).
005c01c9 allocation uses count*2 and 005dab7e destroys this array.
Mesh vtable 008021a8. Direct pointer tagged bit0 or indirect pointer
are both supported. Source geometry palette is independently checked.

All 269 original descriptors (36 PC, 233 USA) checked: 28 PC and 35
USA declare BoneMats and LastBoneMats, encoded type 0xdf287c00,
31 matrices/124 vec4 slots each. PC current base 0, previous 124.
USA bases vary. No other parameter starts within the paired arrays.
98 original PC passes: five actual BoneMats routes, ordinal2 of
LowShadowSkinned, LowPunchOutSkinned, LowTranslucentSkinned,
LowEmissiveAdditiveSkinnedUVScroll and LowOpaqueSkinned. All upload
VS c21..c144. All five MainVS programs are byte-identical, SHA256
074bb1340d58b6d638105acb480decdb685574dcd0327d6d20f12250f8585d02.
2597 USA passes/27132 runs: 514 BoneMats routes over 34 effects,
all VS group1 float count124. No LastBoneMats upload route observed.
All 24 OWN6 palette-bearing pairs verified from original PC/USA
MODELS, exact positions/indices, source material and GIX1 catalog;
18 have source BoneMats descriptor, six do not.

Implemented native bounded row copy with validity tracking, preserves
untouched current/previous slots, rejects nonfinite inputs transactionally.
Read-only original palette and physical PC upload witness checks all
124 register vectors, returns only active palette prefix. Hook integrates
optional GIX1 authentication, original loader/allocator/setter code hashes,
actual original shader hash, owner/palette/material/route/physical upload
double snapshots. Logs at most one successful PC-only capture per mesh,
effect and pass. No source shader activation and no assumed previous
matrix values. Existing owner observation works without optional GIX1.

Actual portable tests: GCC and Clang C++20 -O2 -Wall -Wextra -Werror
UBSan on independently generated fixture; 4032 valid array/offset copies,
19220 one-vector corruptions rejected per compiler, actual 514 source
routes and 24 palettes verified; test memory and GPU values simulated.
Fixture regenerated twice identically: 48512 bytes SHA256
7992d578f8afbee2fadda513ec8193f1c2a0f52d7b2770a329adc92a200c1797.
No full Win32 compile or game execution. Source writer is implemented
and tested but not connected to live source Draw replacement.
Destruction remains 273/818; generation 13 unchanged. No workflow/ZIP.
