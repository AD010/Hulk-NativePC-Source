# Direct generation 13: 1331 mesh owners and exact staging selection

Continuation from the verified 273 resource candidate. Reused all
authenticated originals and prior WIR2/GIX1/OWN5. Two actual private
replays gave identical 74552-byte HSM3OWN6.bin, SHA256
47245061aeab6d1c675e3f0485dea1ba0505b25256e929227f01545aa359f2f1.
All 1264 previous rows preserved, 67 new rigid matches in all 27 new
models: 45 Metal, 22 Plastic, all original PC class bb1a407d. Total
1331 meshes, 535 models, 582 surfaces, 10 source classes, 1307 rigid
and 24 palette-bearing. Exact positions/indices, palette, original
material names/CRC, source digest and independent WIR2/GIX1 verified.
The existing limited 24 highway-overlay duplicate-texture rule unchanged.

GCC and Clang C++20 strict warnings and UBSan passed the actual full
catalog regression, 1331 per-row corrupted source-key rejections per
compiler, old/new version mismatch and all 256 draw mode cases.
Committed header/test Git blobs match the tested local files.
Windows-specific hook now selects only exact generation 13 index,
Models, QuickData, Havoks, WIR2, OWN6; no fallback to earlier banks.
All direct >=11 values still forbid replacement Draw. Original
observation-only mode; no new native shader or live physics claim.

Canonical staging selection now permits generation 12 and 13 as well
as legacy 11 with --stage-pair <private four-file overlay> and
--destruction-generation 12 or 13. Omission keeps legacy generation 11
with overlay, 10 without. Each needs the matching optional WIR2 and
owner bank. The pure generation selector passed three unit tests.
The full canonical staging CLI was not run, and no Win32 ASI built.

Actual independent offline validation: exact base10 index and QuickData,
original PC index, all three experimental overlays and owner banks were
SHA-verified. All three Models/QuickData/Havoks catalogs passed for each
generation. 23 index groups identical to base10; only Models, QuickDatas,
Havoks changed. Every original PC ID retained. The only changed prior
base10 record offsets are the twelve previously proven source-only
QuickData Havok alias records: 21 Stage+48 writes, 20 old/new Havok ID
pairs, all other bytes equal after restoring these fields. This was
verified directly from saved old/new payloads and six typed PC schemas,
not by assuming that all prior base10 offsets are unchanged. No new
alias rewrite. The nine unchanged large archives were not re-read in
this pass, but their exact earlier generation pins are retained.

273/818 destruction closures unchanged, 545 records and 933 missing
models remain. No installation approval, gameplay validation, default
profile, workflow, or ZIP change. The latest parallel original
animation/decompilation and QA commits retained.
