# Scoped original Xbox Havok identity candidate

Category 10 preserves 321 common Havok IDs and 120 common MOPP IDs as
original PC bytes. All 1582 Xbox Havoks, 1018 MOPPs and 365 particle
effects have IDs in the combined index, not necessarily Xbox content.
The 818 source BreakableData records still have 162 direct closures, of
which 75 were exact source payload conversions and 87 retained PC
payloads. Of the 43 source-only QuickData records in Category 10, 12 use
20 shared Havok IDs (21 typed Stage references). The original matching
PC/Xbox metadata identifies Stage+48 as havok, u32, not an inferred field.

New private candidate adds 20 independent native physics aliases, while
all 1726 existing Havok index entries and original payload bytes remain
unchanged. Exact Xbox->PC->Xbox typed roundtrip for each of the 20 source
payloads, PC class signature evidence from 465 original PC packfiles
(75 class signatures), and exact typed roundtrip of each aliased packfile.
Only envelope name and packfile user tag are rekeyed; reversing those
changes restores the original converted bytes. The 20 resources contain
137 serialized rigid bodies. Only the 12 appended Xbox-only QuickData
records are repointed, 21 typed references; original PC QuickData IDs
never edited. All 818 original source records independently roundtrip
using original metadata. All 995 existing datasets scanned: none contains
the 12 rewritten QuickData, 29 embedded instances of the existing 20
shared PC Havoks are untouched. Other index groups and original archive
payload prefixes unchanged. New HAVOKS total 1746; MOPP 1258 and particles
370 unchanged.

Real private outputs, generated using independently adapted versions of
the previously recovered reflection and typed codecs, plus the exact
new core alias/rebind/append operations. Full committed CLI not executed
as a repository checkout. Output identities:
- index.ind: 381984 bytes, 95915d2b9fa3ab050ba57806b0b2811f3d3d30206f85e5ee63619854342c82e7
- HAVOKS.ARC: 7481952 bytes, 8c91cc8f038f4fab2db5c0ff473a8fa458f378fa0a542ab880ea04a02391ba5c
- QUICKDAT.ARC: 2668352 bytes, 3ab31b75976422a49831ce6c9374532ac73682b2ea2fc219d6bc865540023b72

All outputs and report uploaded to owner Library, see private checkpoint.

## Category 10 alias runtime selection

The production ParticleMaterialHook::Install now accepts two explicitly
pinned Category 10 generations. It first attempts the exact alias
index.ind SHA-256. When that matches, it holds that file handle and selects
the matching alias SHA-256 values for HAVOKS.ARC and QUICKDAT.ARC; all
other archive pins remain the original Category 10 pins. If the alias
index matches but either changed archive does not, the generation is
rejected and all pins are released. If the alias index does not match,
the original Category 10 index and archive hashes remain the only
accepted fallback. This prevents a partial alias/base mixture.

The new tools/stage_category10_havok_alias_resources.py composes the
13-file Category 10 package with exactly the three-file alias overlay.
It validates the alias report census, exact index group delta,
preservation of all original Havok and QuickData IDs, the 20 appended
Havok aliases, the 12 modified QuickData rows, the 21 typed Stage
references, byte-identical original archive payload prefixes,
append-only changed records and all final ARC directories. Its output
remains a private staging candidate and explicitly records
runtime_verified=false, asi_included=false and installation_approved=false.

The complete offline package was independently staged and hashed:
2,097,811,936 archive bytes; 1,746 Havok entries; 20 aliases; 12
QuickData replacements; 21 typed Stage rewrites. The C++ generation-pin
policy and Python index/archive invariants have regression tests.
No in-game resource-manager load, dataset residency, native Havok
initialization, collision parity, or gameplay acceptance is claimed.
The remaining 656 source BreakableData records are still outside the
validated direct dependency closure; this is not completion of all 818
destruction records.

Parallel ordered-table/allocator/SharedAnimManager decompilation changes
are retained; those are not a recovered PC Havok world consumer.
