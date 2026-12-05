# Current EoR decompilation continuation point — 2026-12-05, checkpoint 02

Fetch current main first. Never reset parallel NativePC or PC2008 work.
Read the persistent private checkpoint index:
[DECOMP_RESUME.md](https://github.com/AD010/hulk-cloud/blob/main/research/2026-12-04/pc_usa_vm/DECOMP_RESUME.md).
Its update-02 commit is e8361e007a97a39525704cf5a4e4b10790c694b0.
The latest private Library archive contains 130 files and a SHA256SUMS
manifest, including the authenticated mapped USA image, all previous
checkpoint files, new source, objects, reports and deduplicated ledger.
The archive is private research, not a Release; do not publish it.

## Measured matching ledger

| Platform | Examined unique bodies | Matched | Nonmatching |
|---|---:|---:|---:|
| PC | 1528 | 1189 | 339 |
| USA | 871 | 826 | 45 |
| Total | 2399 | 2015 | 384 |

Six additional USA word-level leaf bodies exactly match Clang PPC32
output; owning classes and original signatures remain open.
Six ordered-table query bodies match behavior in 97980 comparisons
against a bounded original PPC instruction interpreter, but do not
match -O1/-O2 machine bodies. The -Oz comparison rejected a relocation.
Do not count these six as exact. No overall decompilation percentage
can be computed from the scoped ledger. PC matches are a union of
optimization variants, not a single full matching build.

## Native source progress

534b6c26eff1f904bb28af975e1c9b9a3bd7fd48 adds
eor_ordered_table_queries.h, verified 32-bit node layout and a regression
in the existing core test. GCC and Clang ASan/UBSan tests pass at
baseline x86-64 without AVX/AVX2. Layout assertions compiled for i686,
PPC32 and x86-64. Runtime callers are not replaced.
Private reproducer commit afcd6265238cf71ff67d2218425d4e615b1624b2.

Both SharedAnimManager subobjects are ordered tables. Table head +0,
tree root +4; 28-byte node child links +0/+4, tagged parent +8,
ordered predecessor/successor +12/+16, key +20, payload +24.
Original destructor PC 004C1590, USA 822FDED0 via callback 822FE668
and veneer 8213B2D0. First payload allocation is 40 bytes and its
object pointer at +0 is destroyed via vslot 0 with flag 1. PC auxiliary
cleanup 004C15F0 releases two pointers and a 16-byte payload separately.
Full ownership, balance and allocator contracts are not yet recovered.

## Next concrete tasks

Resume from saved ledger, not re-extraction. Recover original table
insert/erase and balancing (PC 005FCD90, USA 826B0C60), then payload
ownership, class signatures and destructor semantics. Continue exact
compiler/ABI calibration using the nonmatching queue and PE evidence:
linker 8.0 both, USA Rich header verified, C++ product 006e build 6502
and 2909/5603/6251. Exact compiler and flags remain unproven.
Retain matching, semantic reconstruction and runtime integration as
separate categories; no fabricated recovered class names or layouts.
Before another context limit update both checkpoint pointers with
actual committed evidence and archive hash. Existing Release workflow
unchanged; no new Windows game validation in this pass.
