# Mission state record crosswalk (2026-12-08)

Recovered original PC x86 and USA PPC behavior, not inferred merely from save
byte frequency. Private original binaries and saves remain outside the repository.

| Operation | Retail PC | USA |
|---|---|---|
| Raw array serializer | 004C43E0 | 8230A830 |
| Global array pointer / count | 00871BC8 / 00871BCC | 82E53B88 / 82E53B8C |
| Record stride and ID | 12, +0 | 12, +0 |
| First flag setter | 004A8AAA OR 01 | 822CDD28 OR 80 |
| Second flag query | 004A8B80 | 822CDE48 |
| Second flag setter | 004AA5DD OR 02 | 822CFD40 OR 40 |

The first flag is also consulted by the Mission prerequisite path at 004AA080
and its USA counterpart 822CFA10. The second flag is queried for prerequisite
state. Do not reinterpret the byte as an endian-swapped 32-bit integer.

Original USA mapped image FNV-1a64 fingerprints:
- 822CDCC8..822CDDB0: BE6AD5D328603CE1
- 822CDE48..822CDEB0: DCA431BAFD7BB01C
- 8230A830..8230A8D4: B6FB725E402D5B43

The two private save samples have the mission record block at 4637 (PC, 76
records) and 4641 (USA, 80 records). All 76 PC IDs occur in USA. The first
75 IDs have the same order; the last PC ID is displaced by USA-only entries.
Ordered ID fingerprints (FNV-1a64, normalized little-endian): PC
2C0BE811542D7CF2, USA 381CAFB65DCF9DEC. These offsets/counts are observations
for the two samples, NOT a general save-parser rule.

New typed decoder rejects unclassified flag bits and nonzero bytes +5..+11,
zero IDs, duplicates, malformed sizes. PC-style encoding preserves every
mission ID and both flags, including all 80 USA records. Retail projection
takes a caller-supplied ordered catalog and refuses dropping an extra
record with either flag set. No general claim that unclassified bytes are
padding, or that retail projection is appropriate for the remaster.

Local GCC and Clang C++20 runs with ASan/UBSan: 4096 generated cases each;
both private sample blocks decoded, exact PC block re-encoded, all 80 USA
records round-tripped in PC-style representation, 76-ID retail projection
accepted only because all four extra records had clear flags. The generic
regression is wired into native_pc_save_format_test. No full save emission,
live capture/load or Windows validation claimed.
