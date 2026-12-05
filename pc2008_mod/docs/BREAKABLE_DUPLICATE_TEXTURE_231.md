# BreakableData: exact repeated texture slot constraints, 231 direct closures

Continuation from the verified 207 generation at bdb6afcb5932. Original
PC/USA assets, HULK.EXE and the three 207 archives matched their pinned
hashes. No original archive extraction. Five alternative exact material
role/header keys did not admit additional complete models. The earlier
route function rejects repeated source texture IDs even when the
resulting PC payload would be identical for all slot assignments.

New helper enumerates bounded slot constraints per original PC/USA
rendered pair, using exact source family, surface name, seven header
words and source declaration role. It intersects every paired witness
(including empty contradictory sets), requires at least two distinct
original model IDs, and admits a duplicate-ID target only when every
remaining route yields the same native material bytes. Rendered collision
class is prohibited. Existing exact geometry recipe, footer, texture
identity and source header preservation gates are unchanged.

24 highway-sign overlay models (p_city_highwaysign_overlay01..24):
original source class 4dc5a627, name blinn2, both slots identify the
same texture; eight original paired model witnesses agree on native
class a9d2b907. 24 meshes, 96 vertices, 144 indices. No new collision
blocks. 24 native QuickData records appended, 231 of 818 source direct
dependency closures; 587 records and 998 distinct absent model IDs
remain. Every source QuickData roundtripped; all 231 matching native
records roundtripped; previous payload prefixes, offsets and unrelated
index groups unchanged. This is an offline compatibility candidate,
not proof of source shader equivalence or complete destruction behavior.

Two full independent script invocations produced identical output
bytes and reports. Eight unit tests (four new, four previous) passed.
Tested blobs:
helper 232b4d0cdbe69ae9a22f44ce3d6035f21b963706
tests 571269e1eafa8636c15f62a19bf5121b5014dbaf

Private continuation output SHA256:
- MODELS.ARC (38732640 bytes) 2265d9d41e135a18c3dcb286451130d097372575c565f205744b176f006c4774
- QUICKDAT.ARC (2710272 bytes) d58d22a35f89c6828cac74238548d0374fa579c1518ffb0ca1b522ecc8b8a5ab
- index.ind (385552 bytes) 793f1b5c6a6517c8fa34fcde6995b53612c142dc5cfec9dc5b21338f3fbd5659
- report.json b7e6e2c419dd31927bbb698c428cdb13fb3e317e03d37829708bf68f2b318414
- reproduce_231.py a436fb0974d1b84148b8ed3eac61aa5894f3814fbc2b8df075730367f8220703

The tested private replay uses the previous saved parser and 207 base;
the old canonical Category 8/9 CLI was not altered. No Win32 compile,
installation approval, runtime graphics or Havok behavior verified.
No change to existing installable generation, release workflow,
native_port code or original resources. The next pass must prioritize
remaining Metal/Plastic and unsupported factory/layout semantics, not
repeat these same matching searches.
