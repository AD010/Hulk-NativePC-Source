# Original PC / USA Xbox save serializer crosswalk — 2026-12-04

Read-only analysis of the two exact original user binaries. No original game
bytes, decompiled bodies, private save data or mapped image are published.
This extends the existing save pair audit and known-table codec; it does not
replace the established migration/storage code or install hooks.

- PC SHA-256: 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233
- USA XEX SHA-256: 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0
- Recovered private mapped image SHA-256: aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29
- PC image base 0x400000; Xbox image base 0x82000000.
- Xbox mapped size 21594112 bytes, PE machine 0x1f2, entry 0x824c6158.
- .pdata contains 34183 eight-byte records; 31017 unique first-word addresses
  fall in .text. These are unwind start candidates, not an exhaustive or
  semantically recovered function count.
- Original PC full linear disassembly with GNU objdump; targeted original
  big-endian PPC64 disassembly with LLVM 19.1. Linear sweep can include data.

## Matched save operations

| Witness | PC preferred VA | USA guest VA |
|---|---|---|
| HULK.SAV string | 0x7e91c8 | 0x82025734 |
| state handler using owner vslot +0x74 | 0x4e69a0 | 0x823608f8 |
| state handler using owner vslot +0x30 | 0x4e6aa0 | 0x82360a60 |
| state handler using owner vslot +0x34 | 0x4e6b70 | 0x82360b90 |
| state handler using owner vslot +0x38 | 0x4e6ca0 | 0x82360d68 |
| payload writer | 0x4c4c80 | 0x8230aa70 |
| validation and deserialize | 0x4c4d00 | 0x8230ab10 |
| size helper | 0x4c4e10 | 0x8230ac20 |
| byte-buffer CRC | 0x5fefc0 | 0x826b45b8 |
| normalized name CRC | 0x5ff090 | 0x826b46b0 |

The original USA calls at 0x82360bc8, 0x82360b70, 0x82360bb4 go
through four-instruction branch veneers at 0x8217c3f0, 0x82160db0,
0x82115530 respectively; their final targets are the writer, reader
and size helper above. Do not mistake veneers for actual function bodies.
Common state object offsets include +0x24 (request issued), +0x28
(request-related storage), +0x25 (completion flag) and +0x10 (state).
Both versions poll the owner via vslot +0x44. The numeric statuses are
observations, not complete inferred enum names or a verified runtime ABI.

## Header and validation difference

Both writers build a 12-byte header and compute CRC32 over the supplied
buffer starting at +12. At +4 they store the dynamic size-helper result
plus 12. The original size helpers round to 32-byte boundaries; the
payload writer returns a rounded serialized extent. At +8 each writer
stores a normalized-name hash of its pinned build string:
PC_LOW: 6.10.299530 -> PC_LOW__6_10_299530 -> 0x14485c10;
XENON: 5.8.294792 -> XENON__5_8_294792 -> 0x3e911208.
Both original 256-word CRC tables were compared in full against the
reflected CRC32 polynomial, PC VA 0x85e1d0 and USA VA 0x82e30c68.
All 512 entries match. The name algorithm uppercases letters and maps
non-alphanumeric characters to underscores for these two inputs.
The digit-leading initial-state special case is not used by these names.

PC reader 0x4c4d00 checks the expected dynamic length at 0x4c4d19,
loads the +8 word at 0x4c4d11 but does not compare that word in this
function, then checks CRC at 0x4c4d41. USA reader 0x8230ab10 checks
dynamic length at 0x8230ab44, build hash at 0x8230ab64, and payload CRC
at 0x8230ab80 before calling the deserialization path.
This is not proof that all PC versions accept every possible tag.

The supplied original save pair was extracted privately and checked:
USA size 24544, declared length 24533, tag matches 0x3e911208;
PC size 10176, declared length 10145, tag differs (0xbe99a634).
Both CRCs and both 32-byte roundings match. Therefore do not impose
the PC writer's build tag as a universal input gate. The read-only
audit now reports these checks separately, stops at non-increasing
keys instead of counting shared padding, and preserves the previous
conversion_ready=false verdict. The actual pair still has 242 shared
leading fields, 52 equal values. Five synthetic tests pass, including
header mutations that leave payload CRC intact.

## Audio link established at the actual deserialization boundary

After successful validation, both loaders call the corresponding data
deserialization routine (PC callsite 0x4c4d4a; USA 0x8230ab8c).
Then both pass these seven original category names in the same order:
sfx, vox, vox/vox_ai, music, hulkfx, sfxui, music/combatmusic.
PC category setter target 0x593528; USA target 0x825d75d8
(direct callsite 0x8230aba4). The values originate from loaded float
fields. This is evidence for matching save/audio settings semantics,
not a completed FMOD backend. Preserve category ordering and do not
introduce an independent second settings owner.

Still needed: recover dynamic serialized-size producers, typed field
values, all non-table segments, real platform-specific content-owner
implementation and exact save/load integration. No runtime code,
workflow, binaries or game data changed in this pass. No full
decompilation or Windows gameplay acceptance claimed.

## 2026-12-08 — native PC output boundary (not yet a campaign serializer)

The requested final storage model is the original Windows-style standalone
HULK.SAV, with no persistent Xbox XContent, XUID, XENON tag, BE payload,
HPR mirror or console package directory needed to load progress. A staged
Xbox-format slot is transitional, not the final implementation. Existing
retail and legacy progress must not be overwritten or silently migrated.

The new pure host EncodeRetailPcSaveEnvelope implements the proven PC
writer envelope from 004C4C10 / 004C4C80 / 004C4E10: original dynamic
extent, little-endian 12-byte header, PC_LOW writer tag and CRC over
padded payload. It requires a separately serialized PC payload of exactly
the declared size; it does not transform an Xbox payload or claim the
opaque sections are decoded. Deterministic zero padding is a new native
policy. No live save publication or load hook is enabled by this change.

GCC and Clang C++20 strict warnings, ASan/UBSan, no AVX/AVX2: 4096
synthetic envelope scenarios and 8193 size/overflow rejection scenarios
per compiler. The locally tested new header and test Git blobs are
4f79747e004a825946c12da1c90a2ff9f37408cf and
a51b6b61f7b38360f793d64a9f4e468753f92e72. CRC and name CRC dependencies
matched full source blobs; the 1198-byte extent helper prefix matched
FNV-1a-32 24c59677 (unused guest route not verified byte-for-byte).
The fixture is wired into the existing save format regression.
Outstanding: recover the complete typed record writers/readers, object
references and platform-dependent fixed sections, implement direct PC
state capture and application, prove new-game and campaign round trips,
then replace the transitional XContent calls. No Windows or game test.

## 2026-12-08 — four typed registries, original body crosswalk

Reopened the exact original PC EXE and USA mapped image (SHA256 identities
above). Both private saves were re-extracted via libarchive and validated:
10176/10145 and 24544/24533 total/declared bytes, both CRCs correct.
No private binary/save bytes are added to source control.

PC envelope writer 004C4C80 calls actual body 004C4880; reader 004C4D00
calls 004C4A70. USA body veneers 8212B3A0 and 8216D400 resolve to
8230CCA8 and 8230CFB0. Rechecked ordering of all four dynamic lists:
PC roots 871B78, 871B8C, 871BA0, 871BB0; USA 82E53B10, 82E53B28,
82E53B60, 82E53B70. In each case list head is root+8.

PC 004C09D0 and USA 822FC298 serialize node+24 object fields
+4 (hashed ID), +0 (value word), following node+16. PC 004C07A0
and USA 822FBFE0 load by ID lookup and overwrite the value word,
skipping an absent key. Constructors 004C0800 and 822FC050 register
type +12 and Changed_Event_f/b/i suffixes; original strings verified
in both images. Registration/default routines 004C08A0 and 822FC118
show type 0 float, 1 bool (byte +0), 2 int (32-bit). The raw word of a
bool on USA is not interchangeable with a PC word: the first byte
is the value and other bytes need not be initialized.

Native CaptureUsa authenticates six exact functions, reads all four
lists with key/object consistency, bounds, monotonic IDs, and two
semantic snapshots. Requires caller-controlled quiescence, not installed
as a guest hook. EncodePc/DecodePc serialize typed scalar state into
PC little-endian ID/value pairs, discard old bool padding, require
an exact registered type schema on load. The stricter schema check
and canonical 0/1 boolean requirement are deliberate native policy.
Type provenance comes from original live registry, not guessed from
the private save value words. No claim of pointer-free campaign
sections elsewhere.

Body layout evidence: PC 004C4880/004C43E0 and USA 8230CCA8/8230A830
write first prefix 4 vs 8 bytes, first list, 1 byte flag, second list,
36-byte settings, 8-byte nested prefix, third and fourth lists, 12-byte
records, fixed PC 0x810 vs USA 0x4010 byte block, mid 8-byte records,
56-byte fixed block, 20-byte records and tail 8-byte records. The mid
PC 00477140/00477A30 writer/reader pair resolves IDs and uses
00477880 for progress/index advancement; not a plain registry.
Semantic recovery of these sections and full state application remains.

GCC and Clang C++20 strict warnings, ASan/UBSan, no AVX: each 4096
synthetic typed encode/decode fixtures and 1024 synthetic registry
capture fixtures with actual mapped image pins passed. Wrong pin,
mismatching key and cyclic link rejected. No PPC execution in these
fixtures; native codec tested, not actual game memory. Exact new
header b11420e688c65b43fda45efece773f58fef97bb0 and fixture
2897dcf1ab287b90e72e83606b2833ce5d09cc0e. Existing CI format
fixture calls portable tests; optional fourth argument is original
private mapped image for capture test. Full CI/Windows/game unrun.

## 2026-12-08 — event bit registry behind the 0x810 / 0x4010 block

Reopened private PC and USA mapped images; SHA256 identities match the
previous source audit. PC global 871BE8 is assigned to the owner+12
by 0044C0B0 (store at 0044C0EE). Caller 00449DC0 rejects indices >=
0x4000 and invokes 004C4250 at 00449E08. The latter tests the bit at
+4+4*(index>>5), increments optional category+12 and the counter
at +804 only on a newly set bit, increments +808 when flag byte
is nonzero and +80C on every call unless the second flag byte is
nonzero, then ORs the bit. Return byte indicates first encounter.
USA 82227FC8..8222804C has the same control flow and scalar arithmetic,
using +4004/+4008/+400C. USA reset 8230A070..8230A0A4 clears all
4096 words, leading word and counters; PC reset 004C54F9..004C5523
clears 512 words and the corresponding scalar fields. The leading
word's semantic meaning and the cross-edition index mapping are not
recovered. The registry therefore supports 16384 PC or 131072 USA
indices, not a byte-order-swapped structure of the same size.

The new header implements typed, bounded Mark/Has and explicit
endian Encode/Decode for both original block sizes. A projected PC
block requires an explicit one-to-one index map; unknown set bits,
duplicate indices, out-of-bounds indices and nonzero opaque leading
word fail without data loss. It preserves the three source counters;
this alone is not proof of campaign or category-counter parity
across editions. No default identity mapping is installed. No live
save hook or conversion of private save data is performed.

GCC and Clang C++20, strict warnings, ASan/UBSan, no AVX/AVX2:
16384 Mark operations per compiler, 256 complete byte-image
comparisons per compiler, bounds and mapping rejection tests passed.
The comparison uses an independent per-bit reference, not execution
of original machine code. Verified local Git blobs:
470ffe253c0fcfac935c588a567ae9aa3d45e084 (header),
4f4e5738c8af4dbe06547b6c06380ebbaa1e6179 (test).
Existing CI save-format fixture invokes the new test. Full Windows
compile, live state owner and complete campaign serialization remain open.
