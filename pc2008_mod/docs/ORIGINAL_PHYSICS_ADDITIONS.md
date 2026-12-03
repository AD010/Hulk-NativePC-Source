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
