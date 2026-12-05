# Original USA material loader, source slot initialization and exact descriptor plan

Reused existing mapped USA image SHA256
aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29,
original USA model/index/SHADEREF archives and WIR2. No original archive
extraction or new generated model archive. Original registration calls:
Metal 825df25c and Plastic 825dee94 use common constructor 82642210
with type 0xa9 and masks 0x1ff/0xff. Collision 825dd654 uses mask 0,
type 0x81 and distinct final factory vtable. Common material instance
allocation 82642410 (60 bytes), instance constructor 82642038,
vtable 8206b514 +1c points to source loader 82642708.

The original descriptor reader 825f7620..825f7828 proves the same
wire-to-runtime permutation previously independently recovered for PC:
eight direct byte fields, two late bytes and late halfword, then
four earlier halfwords. Original allocator 825f81a0 selects group
descriptor by ID, allocates block with 16-byte alignment, stores
descriptor pointer and slot storage pointer, calls 82738ba0 with
destination slots, fill byte 0 and descriptor byte extent. That routine
is a byte/word fill, so all slots are initially zero. Alternate original
initialization paths 825f82c0..825f831c and 825f8390..825f83d8 also
call the same fill routine. This proves initial state only. It does
NOT prove zero padding, missing fields, dynamic globals or material
values at a subsequent draw.

Loader 82642708..82642a80: first two wire header words read to
stack, texture count read at 82642788..826427a4. Texture loop resolves
each ID and stores resource pointer to (descriptor+18 + index)*16
from 826427c0..8264280c. Numerics read width 4,3,2,1 in contiguous
slots starting at descriptor+16, counts at +8..+11. Type 0x2e
count at +14 and base at +22, then type 0x2c count +13/base +20.
Each extra reads one raw u32. Preserve header0 as opaque. Header1
equals serialized field count in all 11622 real source records; the
original loader itself does not validate this, but the strict PC
decoder does. The original generic draw code later resolves and uses
material parameters, including EmissiveLevel, AlphaMultiplier, BoneMats,
LastBoneMats and MaterialBlendFactor (82642d68..82642df0); this is
not sufficient to infer their complete live update contract.

Implemented portable C++20 DecodeSourceMaterialPlan on the original
big-endian descriptor, using exact source slot types and original
read schedule. DecodeSourceMaterialInitial consumes exact raw
class+payload, checks material CRC, count/extent/slot/finite values,
returns typed numeric/extra words and separate source texture IDs
(not Xbox pointers or D3D9 resources). Unwritten slots remain explicitly
Unwritten even though the initial memory bits are zero. Output is
transactional on rejection. Integrated AuthoredMaterialRecord::DecodeInitial
and catalog admission using this decoder. Existing live Draw gates
and partial-lane validity policy are unchanged.

Actual independently generated private regression input reads all
original 233 SHADEREF effects sequentially, 77 used material schemas
and 11622 original MODELS materials, independent of the WIR2 field
values. Exact fixture HSM3LDT1, 862160 bytes, SHA256
d65305b04e478badbbde99affdd959457288039dccc88f8441422781b4bf7a53.
GCC and Clang C++20 -O2 -Wall -Wextra -Werror UBSan passed against
the original WIR2 bank: 164915 initial slots, 85593 unwritten slots,
42357 textures, 36212 numeric fields / 53481 words, 753 extra fields,
2817 Metal and 845 Plastic. Every initial block decoded independently
from original wire and reconstructed through the integrated catalog
was identical. 77 truncated descriptors and reordered multi-field
plans rejected; each original record tested for truncated payload,
corrupted CRC and incompatible texture count with a recomputed CRC.
Tested source blobs 73549d21461d6e4b08579c8a1aaa00c204b23784,
880e178f01bc422e9b2e83349c3a8f1f3846acbe and
8c476a12cb71d9ff9a74f762ae70a4fb1619ca36. The portable test used
the existing CRC implementation copied into a minimal header in the
local harness, not a complete Win32 checkout. All original game
bytes and private fixture remain in owner storage, not Git.

No new direct destruction closure (273/818), no generation 13 archive
changes, no shader replacement, Windows build or in-game visual
acceptance. The loader establishes initial material ABI independently
of the old approximate PC compatibility route. Dynamic parameter
writers, texture resource resolution and actual per-draw source state
still need to be recovered/integrated before enabling replacement.
Parallel NativePC decomp and workflows preserved.
