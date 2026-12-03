# Experimental append-only PC physics resource generation

The existing typed Havoks/HavokMopps codecs can now feed a separate
category-4 ARC/index generation. This is not a new physics simulator.
The producer loads and authenticates the original source pairs and original
PC executable, builds PC class signature evidence, converts only Xbox-only
IDs, checks exact source roundtrip, and retains all original PC record
offsets, sizes and payload bytes. The expected additions are 1261 Havoks
and 898 HavokMopps, based on the authenticated original indexes. Shared
321 Havoks and 120 MOPP IDs are deliberately not overridden.

The optional ASI route requires both archives, validates complete
index/footer/extent consistency, rejects changed original offsets and
compares original PC payload prefixes to the private candidate before
enabling the original CreateFileA bridge. Other groups remain byte-identical
in the index. Category 4 has its own map signature; category 3 does not
accept physics groups. The shipped INI remains Category=3 and disabled.
The standard graphics preview installer intentionally does not accept
this experimental physics-only map.

Use tools/stage_pc_physics_additions.py --help with the exact original
source files. Private candidate output is a HulkBridge folder. No automatic
installation, no generated resource bytes in Git. The original resource
consumer will need matching object/model/QuickData references before the
new resources can be useful in gameplay. Do not combine this generation
with an existing graphics sidecar.

Verification in this pass: C11 append-only policy (with the exact
HbGroup, HbU32, HbEqual and HbProps definitions from BridgeIndex.h) and
map tests compiled with GCC -Wall -Wextra -Werror and ASan/UBSan,
executed locally. Producer passed Python syntax compilation.
Full source-driven producer, Windows IAT/ARC integration and live game
loading have not been tested in this pass. The original source file
hashes and counts were independently checked against the locally
materialized original corpus. No claims of runtime physics, destruction,
or graphics acceptance. No release run started.

## Full private-corpus generation and native guard test — 2026-12-03

Re-ran the stage_pc_physics_additions.py producer on the actual pinned PC
and USA Xbox inputs. Both codec source files and the producer have exact
Git blob identities from main; local copies of the required index, archive
and evidence helper functions were used rather than an entire checkout.
Output in private scratch, never committed or installed.

- HAVOKS: 465 retained PC + 1261 converted Xbox-only = 1726.
- HAVOKMOP: 360 retained PC + 898 converted Xbox-only = 1258.
- Result index SHA-256: 2c63282517ec955bb3faaf7ff5765646275104ed6781683b83a7ac079db791a8.
- HAVOKS.ARC SHA-256: fdde264f9c2c2e2314733d772deff46d33536f48fca4dcd03f4b22bf480dbbd1.
- HAVOKMOP.ARC SHA-256: 32350b335f593709143380b75f08e4a9a661f5030248a40e81166a5d74e9a74d.

Optional portable test bridge/tests/test_physics_corpus.c compiled with
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -O1.
Run it with old index, generated index, generated map, old/new HAVOKS
and old/new HAVOKMOP (in that order). The original and staged full
archives passed the actual HbIndex, HbIndexCompatible, HbMapMask,
HbPhysicsAppendOnly, HbArcDirectory and HbDistinctExtents policies.
All original indexed payload prefixes match, excluding the changed
directory pointer. Six mutated-input checks rejected old payload
corruption, catalog corruption and changed old size in both groups.
The C test does not invoke the Windows IAT hook or original Havok runtime.

The two pinned Xbox index variants (46e6... and ad224...) were compared
field-for-field. All 26 groups have identical sets of IDs. 23 group
tables are identical including Objects, Models, Skeletons, Havoks,
HavokMopps, QDMetadatas, Textures and ShaderEffects. Different record
extents occur only in QuickDatas (995/3364 equal), Animations (166/2015)
and Datasets (1082/1114). This proves index extent compatibility for
the identical tables, not independent byte identity of inaccessible
archive copies. Keep the original QuickData/animation source pins;
do not silently merge different generations.

Remaining acceptance: original Windows executable opens this generation,
then the engine actually consumes matched destruction models and physics
resources. No claim of graphics, live destruction or physics parity.
