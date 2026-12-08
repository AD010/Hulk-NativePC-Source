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
