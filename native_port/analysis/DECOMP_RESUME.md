# Current EoR decompilation continuation point — 2026-12-05, checkpoint 03

Fetch current main first. Never reset parallel NativePC or PC2008 work.
Read the persistent private checkpoint index:
[DECOMP_RESUME.md](https://github.com/AD010/hulk-cloud/blob/main/research/2026-12-04/pc_usa_vm/DECOMP_RESUME.md).
Its update-03 commit is 05362a80b7193e11fbfa4948287fa2a7c4331c2e.
The latest private Library archive contains 137 files and a SHA256SUMS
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

## Update 03

Native source b0dc32de5008177a3133f04e7335e5ae9ac129c6 adds
ordered-table search, insertion with red-black rotations, duplicate detach
and representative promotion. Direct original USA instruction comparison:
10000 insertions and search hints, 460 duplicate detaches, 225 promotions;
all live node links, keys, payloads, tags, root and head matched. The 2528
duplicate insertions are a subset of the total. 2315 unsupported ordinary
erase refusals were native-only tests. GCC and Clang ASan/UBSan combined
core passed at x86-64 without AVX/AVX2; verified all local header blob IDs.
No new exact machine-body matching claim, no live runtime substitution.
Private reproducer 7ed99c69253c98bb780112e3de42d67dcbbd7106.

## Next concrete tasks

Resume from saved ledger, not re-extraction. Continue unique-key erase
at USA 826B114C..826B16C8 and PC 005FD070, then payload ownership,
class signatures and destructor semantics. Do not repeat completed
insert and duplicate removal paths. Continue exact
compiler/ABI calibration using the nonmatching queue and PE evidence:
linker 8.0 both, USA Rich header verified, C++ product 006e build 6502
and 2909/5603/6251. Exact compiler and flags remain unproven.
Retain matching, semantic reconstruction and runtime integration as
separate categories; no fabricated recovered class names or layouts.
Before another context limit update both checkpoint pointers with
actual committed evidence and archive hash. Existing Release workflow
unchanged; no new Windows game validation in this pass.

## Update 04 — current continuation (supersedes previous next tasks)

Private checkpoint pointer update ec22bef5787e391b40e206125b6efa32ba8c124a; latest private archive 140 files plus SHA256SUMS. Native commits 2a7bfa8, 1757c7d, defe04b, 9799c66, ab73d8e. Ordered-table arbitrary erase (USA 826B1050..826B16C8) recovered; 10000 insertion and 10000 deletion transitions compared against original bounded PPC instructions (7941 unique erases, 1396 duplicate detaches, 663 promotions); live and detached node fields and head/root match. Reverse clear (826B0B00/826B16D8) recovered, ordering regression passed; not instruction-differential tested. Combined GCC/Clang ASan/UBSan pass. Exact matching ledger unchanged.
Next: allocator internals 826B29A0/826B2720, first payload decrement/zero release 822FDF70, second-table cleanup 822FE038 (PC 004C15F0), constructor and increment callsites. The main destructor does not call auxiliary cleanup; do not merge them without evidence. Follow saved private evidence and latest parallel commits. No live caller replacement or Windows release verification; Release workflow unchanged.

## Update 05 — latest continuation

Private checkpoint index update 1812c551388554d3d02545f2c93ea22187014b21. Base archive remains 04; resume with current main and the new private source-only differential reproducer, not re-extraction. New source commits 2d88b9d, b77155f, b8c1a55, 21696a5, cf607bc. USA 822FD610 successful acquisition control flow and reference increment recovered with explicit object/allocator Ops boundaries; 822FDA00 exact-key cached vector refresh recovered. PPC selector region compared against native 20000 times (15221 reuse, 4779 new slot) on each of GCC/Clang; independent mock-backend acquire/cache regressions pass with strict warnings and sanitizers. Integrated into ownership gate; no Windows execution confirmed. Phase arithmetic is reconstructed, not instruction-differential tested. Original object construction, lower allocator and failure cleanup not recovered; do not use as live replacement. Exact matching ledger unchanged.

Next: 825F3D20 (164-byte constructor), its two +48/+56 subobjects, 825F4810 source setter, 825F43A8 key attach, 825F1320/825F1400 phase, 825F5CC8 cached vector calculation; PC counterparts, ownership/failure semantics and actual callsite integration. See private update 05. No renderer or Release workflow change.

## Update 06 — latest continuation

Private checkpoint index update 2b51e2b8897d9644027245256cc30cd162748e48. Base archive remains checkpoint 04, with subsequent source and source-only reproducible evidence in Git; do not re-extract or redo previous verified algorithms. Native commits 118f975, 6a41a34, d02afd6, a79adfb, 59351cd, d4b0889. Constructor layout witnesses 825F3D20 (164 bytes), 825F6430 (212 bytes) and 826B1838; full resulting object bytes including untouched bytes matched 2000 randomized cases. Phase bodies 825F1320, 825F1388, 825F1400 after lookup matched 30000 tests. Source cleanup/ownership/replace bodies 825EF240, 825F6390, 825F47C0 and 825F4810 matched 20000 tests including call ordering and signed size threshold strictly greater than 4096. Resource acquisition, track cleanup and lower allocator remain explicit mocked boundaries. Both GCC and Clang passed the same 52000 differential comparisons; strict warning and ASan/UBSan standalone tests pass; source/test hashes and four private reproducer hashes verified. Native guards differ on null resource and nonprogressing wrap; no native live ABI substitution. Exact matching ledger unchanged.

Next: 825F43A8 attach key, 825F2B70 track initialization, 825F4288/825F65D0/825F6560 track cleanup and 825F5BF0 destructor, 825F5CC8 vector calculation and dependency 825F4B48, resource acquisition 825B7318/release 825CBFD0, lower allocator, PC counterparts and live ABI integration. See private update 06 for exact field offsets, branch correction, compiler commands and source hashes. No Windows compilation or game validation, renderer and Release workflow unchanged.

## Update 07 — latest continuation

Private checkpoint index update 2d8ac1209579142fe928a8bea81dcfac7c0cbff1. Base checkpoint 04 archive and mapped image hashes reverified; current source and new private reproducers continue without re-extraction. Native commits a1415bb, bd2a979, 56fc52d. Recovered 825F0A48 scratch release (+0/+8/+4 per 12-byte entry, signed count, array size*12 modulo 53), 825F6560 deleting destructor (nested table, resource, optional free by flags bit0), 825F43A8 attach control flow (same-resource bypass; existing replacement; new track; null-resource removal). GCC and Clang independently pass the same 12000 original-instruction comparisons, 4000 per method. Standalone regressions pass strict warnings and ASan/UBSan without AVX/AVX2. Source/test and three reproducer Git blob hashes verified. Dependent operations mocked; ApplyTrack float argument remains a backend contract, native null-allocation guard differs, original destructor pointer return not modeled. Existing ownership gate updated, not Windows-compiled. No live ABI replacement or matching ledger change.

Next: 825F2B70 full track initialization, 825F4288/825F65D0 bulk cleanup, 825F42D8 single removal, 825F2A18 active-state switching, 825F3728 application, 825F5BF0 object destructor, 825F5CC8/825F4B48 vector math, resource/allocator backends and PC counterparts. See private update 07 for exact arguments and reproducer commands. No renderer/Release workflow edits.

## Update 08 — latest continuation

Private checkpoint index update e22006de05afdff9b18b22e73c8bdb7ff69c8036. Verified original mapped image from checkpoint 04. Native commits 11788ee, bb1c3d0, fe7d950, 8a65eb1, dc7b3f9. Recovered 825F2B70 initialization, exact 212-byte layout including untouched bytes, 48-byte resource copy and tagged references. GCC and Clang each pass same 10000 bounded original-instruction comparisons; external ownership/memcpy mocked. Recovered 825F4288/825F65D0 bulk cleanup, 825F42D8 single removal, 825F4360 exact-key wrapper using existing native tree. Cleanup independently regression-tested, not separately instruction-differential tested. Standalone regression passes strict warnings and ASan/UBSan without AVX/AVX2; local blobs match GitHub, including tree dependency. Tests integrated into existing ownership gate, full combined/Windows gate not executed. Exact matching ledger unchanged; no live ABI substitution.

Next: 825F0DB0 reset, 825F2A18 active-state switching, 825F3728 application, 825F5BF0 destructor, 825F5CC8/825F4B48 vector calculations, PC counterparts and lower resource/allocator backends. See private update 08 for reproducible tests and exact field evidence. No renderer or Release workflow edits.

## Update 09 — latest continuation

Private checkpoint index 3a0738bc9f3c4f57b2acca1b7891d229f3f350d8. Verified base archive 04 and all manifest hashes, no new extraction. Native commits 77bd49c, 13f67b0, a0cf441, 62f531b. Recovered weight methods 825F3728, 825F3820, 825F3860 and complete 825EFE08 synchronized-frame arithmetic, 10000 cases per method compared to original bounded PPC instruction execution; same 40000 cases passed independently on GCC and Clang. Activation is a recorded external boundary; finite input and progressing wraps, native rejects invalid nonfinite/nonprogressing phase. 825F0DB0 link reset, 825F2A18 activation control, 825F5BF0 destructor sequence recovered from disassembly with explicit dependent Ops, mock-backend regression only. New combined weight/control standalone tests pass strict warnings and ASan/UBSan without AVX/AVX2. Exact source/test and four private reproducer blob hashes verified. Integrated into ownership gate; full combined gate and Windows execution not performed. Direct git DNS blocked, connector commits succeeded. No runtime substitution or exact matching ledger change.

Next: 825F2538 scratch creation, 825F38D0 weight update, 825F5CC8/825F4B48 vector calculation, 826C3A30 list cleanup, lower resource and memory allocation, PC counterparts, combined/Windows validation and live ABI substitution. See private update 09 for exact field evidence and reproducible commands. No renderer or Release workflow edits.

## Update 10 — latest continuation

Private checkpoint index 6f6f11f12b6da3dec54590bb042c9619bde07b9d. Base checkpoint 04 mapped image SHA256 verified; supplemental private source-only research archive Hulk_Decomp_Research_2026-12-05_10.zip, SHA256 e9e24a5f6e3ed868e30c203c59def6e1e4d6fd144d7ecf82c31c0affdea77410, library file file_000000000ae4820ab76436356fb9ea05. Recovered 826C3A30 list cleanup (10000), 825F2538 scratch creation (4000), 825F38D0 full weight update including 82608390 leaf and 825F3728 apply (12000), same 26000 original-instruction comparisons each on GCC/Clang. Allocation/sample/init/activation callbacks explicitly modeled, no live ABI substitution. Standalone strict warning and ASan/UBSan passed; source blob hashes verified. Ownership gate updated. Exact ledger unchanged. Native commits a250775, f7112dd, c54d658, 92ad1e0, 7a1ddd9, 1ed3d24, e170fc2.

Read EOR_RETIRED_RENDERER_DEPENDENCIES_20261205.md (bce92ce) for actual legacy render removal wiring and unresolved GPU side effects. Release 348 blocked by strict policy test. Release 349 (47532557419, source cfc2f737108c) explicitly requested one-time retry launched; original workflow and policy test restored by hash. Weight-update code after that pin is not in 349. No verified gameplay or ZIP yet. Next: 825F1798/826E1970/826E04D8 sample and buffer initializers, 825F5CC8/825F4B48 vector math, allocator/resource backends, PC counterparts and live ABI integration; inspect #349 actual diagnostic timing and original GPU dependencies before any further removal.

## Update 11 — latest continuation

Private checkpoint index 7ad03b311a31d3b2ae2a5292d5fb9c4c6a5ba508. Verified base checkpoint 04 mapped image and manifest; supplemental source-only research archive Hulk_Decomp_Research_2026-12-05_11.zip, SHA256 116b50a2c3d47a092eca2f5969ec75978bf8d3380a067da3d43a26f1c7edf60f, library file file_00000000518082108ce0df4e08e4cfed. Recovered 826A5B40 bit reader (12000 cases, all 1056 local offset/width pairs), 825F1798/825F1888 vector/quaternion selection (6000 each), 826E08C0 original linear/cubic vector interpolation body (12000). Same 36000 scoped PPC instruction comparisons passed independently GCC/Clang. Dynamic sample and keyframe refresh callbacks modeled; finite inputs, no NaN payload claim. Standalone strict warnings and ASan/UBSan pass without AVX/AVX2; exact source/test blobs verified and integrated into ownership gate. Native commits 7bf9e3d, e1858a9, 33f93ec, c64d9ff, 6fcc4a3, 194ba39. No live ABI replacement, no new Windows validation, exact matching ledger unchanged.

Next: 826E1970/826E04D8 compressed-track initialization, 826A5C60/826A5C98 quantization, 826E0728/826E1B30 interval search and decoding, 826E17C0/826E0330 reset, 826E1CC8 quaternion interpolation and 825F5CC8/825F4B48 active-track vector accumulation, resource/allocator backends, PC counterparts, live ABI integration. Exact field and bitstream evidence in private index and RECOVERY.md. No renderer or Release workflow changes.

## Update 12 — latest continuation

Private checkpoint index a04881321875d2fd6347da43ed88588bc5e93238. Base checkpoint 04 mapped image and manifest verified. Supplemental source-only research archive Hulk_Decomp_Research_2026-12-05_12.zip, SHA256 8f0b19f3daafdcba43a27dbb4e2dd2273a623e6d642424d419a1be14a1784e05, library file file_000000003f94821089b040d9fe31c218. Recovered 826A5C60/826A5C98 signed/unsigned reciprocal arithmetic (512 cases), 826E1970/826E04D8 header initialization before reset (4000 full byte-layout cases), 826DF430 signed extraction (10560), 826DF4A8 vector key and 826E0B08 quaternion key reconstruction (4000 each). Same 23072 scoped original PPC instruction comparisons independently passed GCC/Clang, including original leaf call bodies. Exact source/test blobs checked; standalone ASan/UBSan strict warnings, no AVX/AVX2; test headers integrated into existing ownership gate. No live ABI substitution; complete Windows gate not rerun. Native commits eb06df4, 5e27a76, 1e062e8, 489ed90, 35621b9, aed2830. Exact matching ledger unchanged.

Next: 826E0330/826E17C0 first interval reset, 826E03E0/826E1870 last interval reset, 826DFF40/826E13D0 reciprocal and tangent dispatch, 826DF830/826E0E70 tangent calculations, 826E0728/826E1B30 seek, 826E1CC8 quaternion interpolation, 825F5CC8/825F4B48 accumulation, resource/allocator backend and PC equivalents, live integration. See private index and archive RECOVERY.md. No renderer/workflow edits.

## Update 13 — latest continuation

Private checkpoint index 768acd591e1bd816daaec4c3513b09ad568570bb. Verified checkpoint 04 and 12 manifests; supplemental source-only research archive Hulk_Decomp_Research_2026-12-05_13.zip, SHA256 ea1e6f7009a9d713020f4fd0c073ace5ccc2aa7da83da18fb4c344386a0b4cc7, library file file_0000000095708210bb958b2be1ed8ff8. Recovered 826E0330/826E17C0 and 826E03E0/826E1870 first/last reset (6000), 826DFF40/826E13D0 interval preparation (6000), 826DFBE8/826DFD98 and 826E1038/826E1200 adjacent transitions (5649). Same 17649 deterministic comparisons pass GCC and Clang; actual endpoint decoder bodies included, tangent callbacks modeled. Negative last sample forces cubic interpolation, corrected by differential test before commit. Strict warnings and standalone ASan/UBSan pass without AVX/AVX2; new header/test hashes verified, integrated into existing ownership gate. Native commits d3fa07e, 941a246, eea2f2f. Exact ledger unchanged, no live ABI replacement, no combined Windows validation of new source.

Next: 826DF830/826DF5E0 vector tangent and gather, 826E0E70 quaternion tangent, 826E0728/826E1B30 seek including 826E0040/826E14D0 far scan, 826E1CC8 quaternion interpolation, 825F5CC8/825F4B48 active accumulation, allocator/resource backend, PC counterparts and live callsites. See private index/RECOVERY.md. Renderer and workflow unchanged.

## Update 14 — latest continuation

Private checkpoint index a3824157667806b4eefbd571aa7af783bd8f9d3f. Verified base checkpoint 04 and 13 manifests. Supplemental source-only research archive Hulk_Decomp_Research_2026-12-05_14.zip, SHA256 4bf2a1518837ac253c02b95338b3b9394659079cf420f577c8f87c62e05cf66c, library file file_0000000057b48210b97e7b4905a6ef83. Atomic native commit 656a0e7f7b398c964babee884ad9eb5637a20b5e, verified new and dependent source hashes. Recovered vector gather/tangent 826DF5E0/826DF830; rotation gather/tangent 826E0C58/826E0E70; raw/normalized lerp 826E0A80/826C5C08 and original normalization 82362908; seek dispatch 826E0728/826E1B30, four far scans, complete logical decoder chains 826E08C0/826E1CC8 with real original dependent instruction bodies. 10000 vector and 5000 rotation full sequential samples, plus standalone gather/tangent comparisons =26000 comparison executions per compiler, plus 1500 init state checks. Identical corpora GCC/Clang. No mocked math in integrated sample tests. Standalone strict warnings ASan/UBSan no AVX/AVX2 with -ffp-contract=off passed. Inputs finite synthetic bitstreams, not real game archive corpus or native game ABI; native invalid-input guards differ. Ownership gate integrated, complete current Windows gate and live integration not performed. Exact byte matching ledger unchanged.

Release 349 finished failure at visual smoke test; game Windows compilation passed. All four cases reject draw384/489 command426/624 with 'Unsupported original scalar color space'. Confirmed pixel slot7 word0 0x82004956 low10 0x156 (four signed channels); OriginalScalarImages only accepts 2/254. Previous normal/tangent rejection advanced to next guard. Signed numeric representation is separate from gamma; need verify actual texture format, native upload and AOT sampling semantics, not bypass. New decomp not included in 349.

Next: 825F5CC8/825F4B48 accumulation and transforms, real resource/stream ownership and sample/scratch callsite integration, 825B7318/825CBFD0 resource lifecycle, 826B4320/826B4440 lower allocators, PC counterparts, complete Windows/ABI validation. Separate graphics work: resolve signed texture contract with original pass13 evidence. See private index/RECOVERY.md. Renderer/Release workflow unchanged.

## Update 15b — latest continuation

Private checkpoint index 4e24f79c7f5ec972cb2a14aad393bf82a0936a65. Preserve parallel Update 15 / 3721739 track policy and token work. Verified base and previous manifests; source-only archive Hulk_Decomp_Research_2026-12-05_15.zip SHA256 ab5cdecc9c22ffe0e3c949a2e39a5427d8d15c3ad5477661d124edf462d575f9, library file file_00000000b488820a86c3131365d17187. Release349 signed slot7 witness: frontend_lightmap_dir format29 RGBA16_EXPAND, archive 1024x1024 3 levels, live suffix 256x256. Actual native RGBA16_FLOAT proof now required for signed 0x156 in producer and binder, commit ca525d0; all 1024 sign codes and 64 format codes plus suffix/mutation regression pass GCC/Clang ASan/UBSan. Run350 47549136383 pinned 729f2ecdc441; original workflow and policy restored by exact blob in 57a6947. No verified gameplay yet.

Recovered 822E5B20 transform, 825EF340 angle wrap and 826BE640/826BE6D0/826BE770 axis matrix construction in df8d6ae (5000+5000+3000 PPC comparisons, same corpus GCC/Clang; trig outputs modeled). Standalone strict warnings ASan/UBSan no AVX/AVX2 passed; ownership gate updated, not included in run350 pin. No live ABI substitution, exact matching ledger unchanged. Next use run350 diagnostics, continue 825F4C74 and 825F5CC8 accumulation, 825F2CE8, original trig and resource/allocator/PC/live integration. See private index and RECOVERY.md.

## Update 16 — latest continuation

Private checkpoint index 0f2dd8ceb5020dd6514e5489f7ffbf8b02a4d714. Verified base and checkpoint14 manifests, supplemental source-only archive Hulk_Decomp_Research_2026-12-05_16.zip SHA256 26ea9b22492975a238e9d54f7e4caafaccb79b7adb8f8c287ebb6bd2c79333e2, library file file_00000000812c820a92fa1a286d2a58b5. Original event processing 825F2CE8, list insert 826C3828, range payload/node cleanup 825F64D8 with existing 826C3A30 (2400 cases, actual nested list bodies, allocator boundary modeled), commit 26c5689. Motion finalization tail 825F5DBC..825F5FA8 (4000 cases, actual nested matrix/affine/wrap bodies, sincos boundary modeled), commit c6fe58a. Same 6400 deterministic comparisons independently passed GCC/Clang, standalone strict warnings ASan/UBSan no AVX/AVX2. New source/test and dependency hashes checked, ownership gate updated. Exact ledger unchanged, no live ABI or combined Windows validation. Run350 still compiling independent Vulkan Windows game at last check, 16 passed steps; new source not in its pin. Next 825F4C74 and 825F5CC8 active accumulation and outer walk, original trig, resource/heap/PC counterparts, real resource and ABI integration. No renderer/workflow changes. See private index and archive RECOVERY.md.

## Update 17 — latest continuation

Private index 12d8d57d80d1cf47c35bd767e27b6339c9ad38bd. Verified base and checkpoint16 manifests. Supplemental source-only archive Hulk_Decomp_Research_2026-12-05_17.zip SHA256 64bdaf31f24af7d91f7329ccc97c908a53627b6334b40b1b4f27ac7af4b045a4, library file file_000000000b84820ab9dd4773a545c8c7. Original binary64 trig 82738910/827389E0 and FP32 wrapper semantics 82284A30 recovered, 20028 bitwise comparisons on each compiler including canonical NaN output for finite out-of-range inputs. Commits edac070 and 75d9847. Motion finalization re-tested 4000 cases with original trig arithmetic (same inputs as previous checkpoint, no mocked math); native overload connected. Original channel blend region 825F53EC..825F55D0 recovered, 8000 comparisons each GCC/Clang, commit 70846ff. Total current comparison executions 32028 per compiler, 4000 rechecks of previous corpus. Exact source/test hashes, strict warnings and standalone ASan/UBSan pass without AVX/AVX2. No full game ABI substitution, real resource corpus or combined Windows validation. Exact ledger unchanged.

Next: 825F4C74..825F53EC time advance/frame/linked-phase branches, 825EFC40/825EFCB8/825F23B8/825F0418/825EFE08, 825F55D0..825F57FC null resource/callback/events, outer 825F5CC8 walk, resource/heap owners, PC counterparts, real resource and ABI integration. Run350 still independent Vulkan Windows compile last checked (16 stages passed); new code not in pinned revision. Preserve parallel PC2008 work. No renderer/workflow edits. See private index and archive RECOVERY.md.

## Update 18 — latest continuation

Private index 9e0df9bc7697dbf50ba1aa30dfe70302f695238c. Verified base and checkpoint17 manifests. Supplemental source-only archive Hulk_Decomp_Research_2026-12-05_18.zip SHA256 08ea321868c4d66f9196185d093291bbc776b5858e00e5158bcec25e9ebca4b4, library file file_0000000014f4820a83d439906ac394c8. Atomic e18c478: 825F0418 angle sample 6000, 825F23B8 vector sample 6000 plus 4000 connected 825F1798 original selector, 825F4D38..825F4D74 frame advance 6000 (original +136 upper bound, not lower), 825CC048/825CBFD0/825B5940/825B62E0/825B6120 resource reference ownership 6000. Dynamic decoder, locks/table/virtual operations explicitly modeled. Atomic df3e419: 825F5CE0..825F5DBC outer active traversal 4000, saved-next mutation and accumulator selection, 825F4B48 callback modeled. Same 32000 cases GCC/Clang; combined new regressions pass strict warnings ASan/UBSan, no AVX/AVX2, exact local blob matches. Existing ownership gate extended, full combined Windows/current game integration not verified. Exact ledger unchanged.

Run350 Windows game compilation passed; 23 stages passed, cloud Vulkan visual test in progress last checked. No verified menu. New changes not in pinned build. Next finish 825F4D74..825F53EC frame wrap/end/linked phase and 825EFCB8 delta, 825F55D0..825F57FC callback/null resource/events, full 825F4B48, 825B70D8 acquire and native provider/heap, PC equivalents, real resource and live ABI integration. See private index and archive RECOVERY.md. Preserve parallel PC2008 work; no renderer/workflow changes.

## Update 19 — latest continuation

Private index 19e6e758de1d0ec4feb5c77a2aa7f6d14bd69862. Reused verified base and checkpoint18; supplemental source-only archive Hulk_Decomp_Research_2026-12-05_19.zip SHA256 c19e4b6fe50141a3d550fafc147e7ac9567214ef2231aecaec131afbfac10855, library file file_000000006eec820abe720a394d218d72. Atomic 7dc1955: 825EFC40 event range allocation/insertion (4000 original instruction comparisons including list bodies; allocator modeled; original allocation failure leak preserved only as witness), 825EFCB8 angular unwrap and motion delta (6000 comparisons including actual original axis dispatch, matrix/affine/trig math). Atomic 2d841e7: 825F560C..825F5774 null-resource blend (8000 comparisons; both full-weight overrides use +207). Same 18000 finite valid cases passed independently GCC/Clang. Combined two new regressions strict warnings ASan/UBSan no AVX/AVX2 passed, exact blobs and dependencies checked, ownership gate extended. No full current Windows gate or live ABI replacement, exact ledger unchanged.

Next 825F4B5C..825F4D38 prelude/sample cache, 825F4D74..825F52D4 frame-end/linked phase, 825F52D4..825F5380 weights, 825F55D0..825F560C events, 825F5778..825F57FC callback/persistent weights; 825B70D8 acquisition inspected, provider/heap/PC equivalents and real resources/live integration remain. See private index and archive RECOVERY.md. Run350 passed 23 stages and game compilation; cloud visual QA in progress at last check, no verified menu. New methods not in pinned build. Preserve parallel PC2008 work; no renderer/workflow edits.

## Update 20 — latest continuation

Private index 687d9ea859b0b751921bcb018b8378c4dd051dfc. Original mapped hash verified, checkpoint19 manifest verified. Source-only archive Hulk_Decomp_Research_2026-12-05_20.zip SHA256 b40bee97a653e014f0e91dfa73a8be0992ace3d49715c1ef043ac9029408b47c, library file file_00000000fdfc820ab38739dd6193c641. Atomic 56e8cab: original resource acquire 825B70D8 and pending retain 825B6198 (6000 original instruction comparisons); factory supplies location, provider performs actual load; pending retained on failed load, provider/group/lock/table/virtual boundaries modeled. Atomic d010151: 825F4B5C..825F4C74 prelude, 825F52D4..825F537C blend weights, 825F5778..825F57F4 callback/weight tail (4000 each, 12000 total; weight update and callback modeled, mutation checked). Same 18000 cases passed GCC and Clang, combined standalone ASan/UBSan strict warnings no AVX/AVX2, exact source/test blobs verified, ownership gate extended. Full current Windows gate and live ABI not validated, exact ledger unchanged. Run350 still cloud visual QA, 23 stages passed, no verified menu. Next initial sample/cache 825F4C74..825F4D38, frame end/wrap/linked phases 825F4D74..825F52D4, delta dispatch 825F537C..825F53EC, events 825F55D0..825F560C, stack cleanup, provider/group/heap, PC equivalents and live integration. No renderer/workflow changes. See private index and archive RECOVERY.md.

## Update 21 — latest continuation

Private index 04e459090c2270789e50064ad12da47505cf4c30. Reused authenticated base and checkpoint20 manifest. Source-only archive Hulk_Decomp_Research_2026-12-05_21.zip SHA256 07121b887d5040308089ba953713e5cca513b529dc2fbdc46df2831211c0828f, library file file_000000009830820a90890eb3fce3382d. Atomic a4467cd: initial cache/sample 825F4C74..825F4D38 4000, delta dispatch 825F537C..825F53EC 4000, original range transfer 825F55D0..825F5608/826C3910 4000 including real nested event/list bodies. Atomic bbc1e51: unlinked boundary 825F4D74..825F50A0 6000, mode2 removal only forward and asymmetric callback/event order. Atomic 7315abe: linked/saved boundary 825F50A0..825F52BC 6000, joined weights and accumulation 8000 (corrected previous ordinary replacement bug and separated captured group from live flags). Same 32000 comparison cases GCC/Clang; six combined standalone regression functions passed strict warnings ASan/UBSan no AVX/AVX2, exact blobs verified. Backend dependencies modeled where specified. No full current Windows gate, whole method test or live ABI; exact ledger unchanged.

Next compose full 825F4B48: captured axes/angle, stack range initialization/cleanup, actual removal 825F52CC, separate callback at 825F5778 from common persistent weight tail 825F57A0 (normal resource and enabled null-resource skip callback). Then full differential, outer walk 825F5CC8, actual resource/heap/provider/PC counterparts and live integration. Release350 finished failure after Windows game compile (27 passed steps), cloud visual QA rejects Draw483/489 command598 missing archive/runtime image identity and Draw1369/1399 command1413 unowned direct XDK texture at all four resolutions; incomplete clear-only timeline also present. Earlier signed FP16 draw384 rejection advanced to later draws, no verified menu. Need original texture owner/resolve/capture investigation, no bypass. No renderer/workflow changes. See private index/RECOVERY.md.

## Update 22 — render priority after failed Release 350

Latest completed Release 350 run 47549136383, pinned 729f2ecdc4412aaa363784961931359312189368. 27 steps passed including Windows game compilation; cloud game visual QA failed. All four resolutions remained in intro (2 resolved EoR frames, 1 visible, no menu/gameplay). The earlier attached incredible_hulk_029.log is from f9bc4d317801d, not this cloud build. Exact private QA private_qa/run-350-729f2ecdc441-attempt-1.json. Prior signed FP16 blocker no longer reported.

Draw483/489 command598, PPToneBloomDOF pass0 effect0xab8cc705: prior Resolve destinations cover slots0/1/3/4; slot2 exact captured runtime image 1024x1 BGRA, fetch [08004802,0fdca086,000003ff,00280c14,00000003,00000200], linear base-only storage. Original source PS digest 23aa68f0cc17d450c51f0ee0b42e3c77cc0ccbbeba53f780202dfae9af2470d4, VS c4c3ea4a66c83cf4e9c881bfc175fe5914093d862ee52fbdc63221d637cc7e8a. Independently read original CTAB Source2Map type11 and actual texture-fetch instructions 22,23,24 slot2 dim0; other sampled slots0/1/3/4 dim1. Source SHADEREF.ARC SHA256 c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd. Root mismatch: OriginalScalarImages admitted captured runtime pixels only as Native2D, uploader/cache likewise, binder required fetch dimension equal shader view. Commit 4ee3f698adbd9f99de378702127799ee6126de87: allow verified one-row unsigned linear BGRA base-only storage for shader-reflected Native1D; keep original capture descriptor and bytes, create real TEX_1D image, separate per-view cache, binder checks actual native shape/format/mip and original owner; no guessed resource or relaxed 2D checks. Local exact helper blob 01eb1a22dc21e0b6d96b738d824d6d4987423e4e GCC/Clang ASan/UBSan strict warnings passed width1..4096, invalid height, 64 format codes and flag mutations. Added exact capture byte/ownership/endian regression 8ab62070743032f7cb48f75ed183830d2c57b3fe, pending combined CI execution.

Next Draw1369/1399 command1413 Particle2 pass9 effect0xb222765b: original PS c536cddc967628de97e43d0c18558be94993f9303e53a6c808867bfb680bdf1a, VS 0001b62d335e2c3e1835006c1e4e349a99a0cc6d0ccb9416382345034b6bd714. Actual slot0 depth Resolve, slot1 ParticleMap BC3 RGB gamma with mips, live XDK 0xf4142000 no owner. Original 82640930 reads EParticleShaderData2 r4 fields +60,+64,+76,+72 and supplies each ERTexture wrapper+20 to parameter setter 825F6D58. Class vtable8206b458/size80, ERTexture vtable82070cb8; pointer to method in original image at820e1760. Existing cache only learned material rows and missed this explicit source path. Commit 744e4f20dfcfe43553eef1bbe2e61ae9d1e560ce captures real candidates at original method entry, reuses existing wrapper+24/bound/hash validation, preserves current Draw revalidation and ambiguous-owner rejection. Source-pinned codegen entry added to existing hook generation/seed and regression, no fabricated host PE address. Local exact candidate blob bc4ba92711398f27cc244d152010a46b34f71fe1, exact cache/helper region f1337491fa102b57bcd718ceaf48ecb492c069c3. GCC/Clang ASan/UBSan tests valid, stale, invalid class/vtable, missing field, overflow and conflicting current ownership. Static original path confirmed; whether that exact live ParticleMap was learned is still unverified. No actual archive hash claimed for slot1. No fallback CPU mip substitution. Commit b5f8fefa999458bdc2d5967142b0101d1f081708 adds exact source-pair and native SPIR-V reflected slot/dimension checks to existing private bank preflight. Full current Windows build/codegen and game replay not executed yet. No renderer guard bypass. No new game ZIP. Preserve parallel PC2008 changes.

Decomp resumes from Update21 (full 825F4B48 assembly, 825F5CC8, provider/heap/PC counterparts/live ABI); no claim this render pass completes decomp. No global exact ledger change.

## Update 23 — original animation track update logical body

Main source commits a3f7fb6deea94ded502c82df0e220c0814f6a944, 9cc764259c54a6f90209f5e7000f0d1efdea78d2, 17499451cc618822aa5336b9e99fe60efeb42b45, be4fb5fee75bd17060099aad1f58f3bae51198ba. Private differential reproduction and detailed recovery notes: hulk-cloud c6fcce2a093583656cd8247ab19e13ac6c62febd, research/2026-12-05/track_update_23/RECOVERY.md.

Reused existing mapped USA checkpoint04 image SHA256 aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29. Recovered frame advance 825F4D38..825F4D74, split null-resource callback 825F5778 from common weight tail 825F57A0, recovered removal 825F42EC..825F4344 and deleting destructor 825F6574..825F65B8, captured original pre-sample axes/channel. Composed complete logical body 825F4B5C..825F57FC of 825F4B48 in eor_anim_track_update.h, with 10 fixed regression cases in existing ownership test. Same 16000 frame/tail region cases, 12000 removal/destructor region cases, 12000 extended/replayed edge cases and 5000 full-body cases per GCC/Clang. Full body matched logical memory and call trace, including 77 removal cases; combined nine standalone tests passed ASan/UBSan strict warnings, no AVX/AVX2, ffp-contract=off. Selected lower ABI boundaries modeled, finite nonaliasing inputs and empty initial event/destination lists. No native allocator lifetime proof, real archive corpus or live integration. Logical witness is NOT a live PPC replacement. Original deletion branch still reads retired track fields in common tail; do not substitute ordinary C++ delete.

Next: external traversal 825F5CC8, lower removal 825F0DB0/825F0A48/826B16D8/825CBFD0 and original allocator 826B2720, then actual resource/provider/heap and native lifetime/ABI integration; retain original PPC until verified. No full Windows build or gameplay test; prior renderer changes preserved, Release350 still last known visual QA failure. No Release dispatch, no game archive extraction or game ZIP. Exact global ledger unchanged.

## Update 24 — connected animation owner update and original pool release

Main commits 27c910340527b071d4d2e0a2b6e3cd03d3f29654, f9e30277795b96cd02c5062f6fd6535ea2ea05d8, db9493e06b0fd569b149ada879144b535f74544e. Private exact reproduction hulk-cloud ddc7bfee9702609df85b3d2ba4b20cdd372d6561, research/2026-12-05/owner_update_24/RECOVERY.md. Reused mapped original SHA256 aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29. Recovered 826B2354..826B23DC pool recycle (826B2720 lower body), 825F0A54..825F0AE4 decoder storage, 825CBFE0..825CC034 unmanaged resource release and manager routing. 4000 original instruction comparisons each per GCC/Clang, final memory and write/call trace match, lock/managed/virtual boundaries modeled. Original pool release overwrites block+0 and updates free list/count; not a native object lifetime proof. Cached-size path avoids rewriting cache fields. Recovered complete logical 825F5CE0..825F5FB4 outer body of 825F5CC8: 4000 per compiler, original nested math/trig/list/event bodies, modeled track update. Connected actual outer and inner 825F4B48 bodies: 2000 cases per compiler, 4264 track calls, 55 removals, matching final memory and callback/allocator traces. Selected lower boundaries modeled and no heap reuse in connected tests. Fixed 12 outer and 10 connected digest regressions added; combined four standalone tests passed ASan/UBSan strict warnings no AVX/AVX2. All 36000 differential executions across two compilers, not 36000 distinct scenarios. No live ABI or complete renderer verification. Preserve concurrent PC2008 sampler catalog work. Next recover unlink 825F0DB0, link-table destruction 826B16D8, managed release 825B62E0, pool allocation 826B27A0, slab/lock/lifetime and real decoder/provider/resource corpus, PC equivalent and safe integration. No global exact ledger change. No renderer code changes, Windows build, release dispatch or game archive extraction this pass.

## Update 25 — original pool allocator and animation links

Source commits 3f99a6f41ec54af8f7d1bc382aae8899a153fd3a, 5cb3c114a71c0642bff014477dfd4a4e279302d8, 7dbdb9e51529e19c7378170d49c5f7f1e2cbcc44. Exact differential scripts, VM additions and recovery notes: private hulk-cloud 4278e15cd8aa5e611d9e57298717a0ce85cbc32c, research/2026-12-05/pool_lifetime_25/RECOVERY.md. Reused checkpoint04 mapped USA SHA256 aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29. Recovered logical 826B27A0 pool allocation, 826B16D8 link table destruction, 825B62E0 managed resource release, 826E56B0 slab growth (stride <=2044, corrected exact inclusive cutoff), 826B2678 unused class traversal, 825F0DB0 reverse links and actual unsigned lookup 826B0918, 826E5788 page reclaim and 826E59E0 destruction. 22000 distinct suite scenarios, same cases across GCC and Clang = 44000 differential executions, final memory/trace/return matched, including release and subsequent allocation of 212-byte blocks. Combined four standalone regressions passed strict warnings ASan/UBSan, without AVX/AVX2; verified exact tested blobs. Lower metadata/backing heap and locks, auxiliary reference 825B6120 and real resource callbacks/table operations still modeled, no unified allocator/animation live ABI. Need recover/compose these lower boundaries and prove lifetime/reentrancy before replacing PPC. No renderer changes, no Windows compile/gameplay test or Release dispatch, no game archive extraction or ZIP. Preserve concurrent changes; exact global ledger unchanged.
