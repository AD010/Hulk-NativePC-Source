# EoR matching continuation: function census and fixed layouts — 2026-12-05

Continues HULK_EOR_MATCHING_BASELINE_2026-12-05.md without modifying the
Release workflow or rebuilding the delivered archive.

## Original USA function records

Read the mapped original PE header (machine 01F2, image base 82000000),
then its exception directory (RVA C1800, size 3CA68), not the entire
padded .pdata section. The original mapped image and PC EXE match the
previously recorded SHA256 hashes. The exception directory contains
31053 non-overlapping, ascending records, of which 31047 carry the
ordinary 32-bit flag and six are special save/restore helpers with
that bit clear. The ordinary ranges contain 6838756 bytes. Code is
checked against .text and PSFD00 executable extents. Special helper
ranges are conservative exclusions, not classified as ordinary bodies.
All 714 previously matched USA size leaves are outside the directory.
Therefore 31053 is NOT the denominator of all original functions.

A scan of relative BL instructions in those two executable regions,
with exact four-instruction .xidata veneer resolution where needed,
found 17057 distinct candidate destination addresses. This is not a
count of fully identified functions. Admit a new short body only if a
direct caller falls inside an ordinary pdata extent, the candidate is
outside recorded ranges, starts at zero padding or a known boundary,
has the verified two-instruction shape including blr, and is not in
the earlier size-leaf set.

78 newly recovered bodies match C++ compiler output byte for byte:
28 word loads, 4 byte loads, 1 halfword load; 12 word stores,
9 byte stores; 24 immediate returns. All use ordinary typed C++.
The generated source fixes observed field offsets using offsetof.
It does not assign unknown owning classes or infer the missing
fields. In particular not every word load is known to be an integer
rather than a pointer or bit representation. Compare ELF32 BE
function sections without relocations and without instruction
normalization. A mutation of one compiled instruction reduced the
matching count from 78 to 77.

Private source and reproducer: AD010/hulk-cloud
6ca181508839274a8429ac7149e48325340f3375,
research/2026-12-04/pc_usa_vm/match_usa_referenced_leaves.py
and recovered/usa_referenced_leaves.cpp.
Exact script/source Git blobs:
97d3a12e27e950e2de298400929343bf80669d34,
e241e2e44edbe09ee0cb7dfbcec95508f432a295.
Local generated report SHA256:
32e98b2c189b03b1f86c65ab1980375b13c45cb7faf494fe5fd6a1c7c0254d77.
Local pdata.csv SHA256:
155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a.

## Attribute vtable crosswalk and layout contracts

For EAttribute, EAFloat, EAInt and EABool, verify 20 slots per class
per platform (160 entries), with the same first six prior reflection
witnesses. PC slot 10 returns the string immediately following the
80-byte table. The EAInt string int\0 happens to look like a code
address when interpreted as a word; a mere executable-range check
would incorrectly extend the table. USA slot 10 is a string pointer
via lis/addi and the following table boundary is padding or string.
Resolve known veneers, do not infer semantic equivalence of all slots
from their positions. Confirm these two roles in all four classes:

| Class | Slot 10 | Slot 11 | Allocation request PC/USA |
|---|---|---|---|
| EAttribute | <error> | ? | 12/12 |
| EAFloat | float | f | 16/16 |
| EAInt | int | i | 16/16 |
| EABool | bool | b | 16/16 |

EABool slot 16 loads raw byte at +12; PC 0045D960 and USA 826B36D0.
Matching test compiles four PC name getters and four PC byte type
codes, four USA type codes and the USA raw bool getter. All thirteen
match. PC raw bool remains nonmatching: original mov al,[ecx+12],
Clang movzx eax,byte ptr [ecx+12]. No assembly trick or normalization
is used to count it as a match. USA string-pointer getters are decoded
but not counted as binary matches in this pass.

Private script and recovered source: AD010/hulk-cloud
50574fd7c173d4d05652c82766808ca264ede7eb,
research/2026-12-04/pc_usa_vm/match_attribute_vtables.py and
recovered/pc_attribute_leaves.cpp, recovered/usa_attribute_leaves.cpp.
Crosswalk CSV SHA256 78e54566bfca80bf2dded0d9d8649458299792ba40849776be30390b1b32390c.
Report SHA256 2b3f0bf3594693a5ba5da22024890eaea36ec5c15dc7f3209ad7f7e095c488c3.

The new eor_original_layouts32.h fixes original metadata prefix,
attribute/observer and pointer-list node offsets with static_assert.
These are 32-bit data-layout witnesses; addresses are integer tokens
and the original byte order must be decoded. They are not native
64-bit classes. The native attribute core now provides the original
static type labels and codes without introducing fake virtual dispatch.

## Deduplicated matching totals and tests

PC 1181+8=1189, USA 714+78+5=797. Total 1986 distinct original bodies
across platforms, 91 new. Previous PC size matches remain a union of
two optimization configurations, not a single matching build. This
is not an overall percentage or an entire module match. PC has 339
tested nonmatching bodies including the new raw bool case.

The combined existing core regression compiled and ran under GCC
C++20 and Clang C++20 ASan/UBSan with strict warnings,
-march=x86-64 -mno-avx -mno-avx2. The new layout assertions also
compiled for i686 Windows and big-endian PPC32. Original full Xbox
ABI, compiler versions and unassigned class members remain unresolved.
No runtime replacement of all these original bodies or Windows game
validation is claimed.
