# Destruction 258: exact live owner crosswalk admission (capture only)

Reused exact generation 258 (2415 models, 2468 QuickDatas, 1746 Havoks)
and the saved original PC/USA model corpus, WIR2, GIX1 and OWN4. No
original archive extraction or new resource conversion. Two private
replays reproduced byte-identical HSM3OWN5.bin and report, 70800 bytes,
SHA256 cdd250690d2a33e43e8f3e4198c0243e0cd66f9c3470df08a47638d3325fd9ee.
Exact ordered position/index bytes, model/group identity, palette,
original material name, source CRC/class and geometry catalog identity
were checked. All 836 prior rows unchanged. 1264 rows total, 508
models, 553 surfaces, 10 Xbox classes, 1240 rigid, 24 palette-bearing.
428 new rigid rows in 136 models: 379 Metal, 12 Plastic, 24 highway
overlays, 12 class 67c34f4a and one f490db71. All new PC classes
are in the existing six exact original factory witnesses. The special
24 overlays admit duplicate source IDs only for the exact named 24
models, source class 4dc5a627, PC class a9d2b907, one native counted
ID matching both source IDs, no extra native texture, rigid geometry.
No general relaxation for repeated texture IDs or shader equivalence.

The existing original loader and one-use draw observation path now
recognize explicit direct Data generation 12 with pinned index, Models,
QuickData, Havoks, WIR2 and OWN5. Redirect mode rejects generation 12.
Native shader replacement remains prohibited for all direct generation
values >=11, including unknown values. Original capture requires
ExperimentalWorldOwnerCapture=1. Texture generation selection uses
the already verified unchanged TEX1/TEXTURES pins. No fallback to
older owner tables. Default profiles, old generation resources and
workflow unchanged. The staging CLI has not yet been extended to
generation 12, and this is not an approved install.

GCC and Clang C++20 strict warnings with UBSan both passed the actual
1264-row source catalog test, 1264 material-key mutations per compiler,
old/new version mismatch and 256 capture/replacement combinations.
The portable regression checks the source catalog, not actual GPU
state. The Windows hook changes have not been compiled/run in game.
No new destruction closure: 258/818, 560 remain. No native lighting,
skinning or new shader execution claim. Parallel NativePC decomp
through df3e419812f9 retained. Private replay and bank saved in Library;
do not regenerate the bank unless explicitly checking reproducibility.
