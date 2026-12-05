# EoR original attribute core and packed vector codecs — 2026-12-05

Continuation of the preserved class-registry, vtable and pointer-list work.
Original PC EXE, original USA XEX and recovered mapped USA image hashes
were independently rechecked (6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233,
346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0,
aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29).
The existing mapped image and factory/vtable audit data were reused.

## EAttribute core

Both constructors initialize original +4 to reference count 1 and +8
to null observer head. The observed original observer objects have a
next link at +4 and virtual notification slot +8. In Notify the next
link is loaded BEFORE calling the virtual handler; preserve this
ordering even if the current observer removes itself.

| Reconstructed operation | PC witness | USA witness |
|---|---|---|
| Base initialization | 005FD830 | 826B21C0 |
| Reference decrement / destroy on zero | 005FD8C0 | 826B2028 |
| Observer notification | 005FD8D0 | 821B21B8 via 826B2050 |
| Observer unlink | 005FD900 | 826B2088 |
| Replace observer head | not separately matched | 826B2080 |
| Transfer observer head | not separately matched | 826B2058 |
| Float copy/notify | 005FE040 | 826B2D38 |
| Float truth | 005FE020 | 826B2D10 |
| Int copy/notify | 005FE4F0 | 826B3268 |
| Int truth | 005FEDE0 | 826B3250 |
| Bool copy/notify | 005FE8C0 | 826B36D8 |
| Bool raw getter | 0045D960 | 826B36D0 |
| Bool text parse | 005FE8E0 | 826B36E8 |
| ASCII case-insensitive comparison | 0064E20E (C-locale path) | 8273D250 |

EAFloat, EAInt and EABool original constructors initialize value at +12.
Original bool copy preserves raw byte, while text parse accepts true or
false case-insensitively and writes canonical 1 or 0. Invalid input does
not change the value; equal-value valid assignments still notify.
Float truth uses ordered zero comparison; both signed zero values
compare equal and unordered NaN produces true. Native binary32 logical
semantics do not reproduce alternate FP modes/exception flags or
signalling-NaN copy effects. Original locale-specific non-ASCII behavior
is not inferred.

The native typed implementation in eor_attribute_core.h is NOT the
original packed ABI, a complete EAttribute hierarchy, or a recovered
serialization backend. In particular native observers are non-owning;
callers must keep the saved successor alive. The original integer and
float binary I/O dispatches, bool stream adapters, other vslots and
allocator/reference-acquisition paths remain to be reconstructed.

Native commit 550c1ceb627ecb5e21d689edf8a59648d8068d80.
Private test-only PPC differential fixture 9f861f5e5c4a67965fcad9da0c14415d4ad606b9
(research/2026-12-04/pc_usa_vm/attribute_differential.cpp and .py).
20,000 original unlink executions plus 20,096 ASCII comparisons against
true/false passed with no native mismatch. Tests also cover raw bool
values 0..255, equal-value notification and self-removal. No original
code bytes are published.

## Engine packed vector3 codec

Four USA leaves:
- 826C3BC0: unsigned byte -> binary32 times 0x3b808081.
- 826C3C20: sign-extended byte -> binary32 times 0x3c010204.
- 826C3E90: binary32 * 255, clamp [0,255], truncate to byte.
- 826C3F80: binary32 * 127, clamp [-127,127], truncate to byte.

Reciprocal constants read directly from 8204A720 and 82072998.
Other original constants: 255 at 8204A790, zero at 820005A0, -127 at
8207299C, 127 at 820729A0. Signed decoding -128 yields 0xbf810204,
not -1.0. Do NOT substitute for GPU vertex-fetch SNORM8 without
an independent original caller/format witness.

Direct signed decode calls found at 822E2A9C, 822E35EC, 822E4014,
82386408 and 823BAB90; signed encode calls at 82239338, 822E284C,
822E3314, 822E3DC4 and 823BAA0C. At 822E284C the result is written
through the original stream vslot +12 with size 3; 822E2A9C follows a
size-3 read through vslot +8. Other indirect callers are not enumerated.
The PC counterparts are not independently matched in this pass.

Native integer arithmetic reproduces default binary32 rounding,
without dependence on host MXCSR/FTZ or AVX. NaN input is refused;
original non-default FPSCR modes and FP flags are not reconstructed.
Both signed and unsigned codecs are tested using actual original USA
instructions, interpreted in a bounded test-only subset with 32-bit
effective addresses and single-precision rounding after multiplication.
1536 decoded lanes and 21468 encoded lanes match exactly; GCC and
Clang tests additionally cover all byte values, adjacent threshold
values and randomized binary32 values.

Native commit 029f7a3e919f8df0fa3efa744f3ff761282a303e.
Private differential fixture 445d1a6e0292bbab594cd965cccb53c2d9d35313.

## Combined baseline core test

Exact committed CI source blob 13f458c2c5972a6e5d64dbf9449d0392830872e5
and all locally used headers were compared by Git blob hashes.
The existing combined eor_vm_integer_ops_test.cpp was compiled and
executed locally under GCC C++20 strict warnings and Clang C++20
ASan/UBSan with -march=x86-64 -mno-avx -mno-avx2. Both passed.
The GCC executable disassembly had no AVX instruction mnemonics
in the checked code. This is a local baseline core result, not proof
of a baseline game executable, Windows API compatibility, frame rate
or graphics-device support.

No workflow or prior ZIP was changed. These modules are portable
source-level reconstruction and tests, not yet a replacement of
all live original call sites in either NativePC or the PC2008 bridge.
The Vulkan game still requires a compatible driver/device; removing
PPC or AVX alone cannot make the existing Vulkan backend run on
a non-Vulkan GPU. No full decompilation percentage is inferred.
