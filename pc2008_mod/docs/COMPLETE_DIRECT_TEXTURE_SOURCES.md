# Complete authored texture source namespace for direct Data

OpenCompleteDirect now opens the authenticated original texture ARC,
base TEX1, HDX1, WIR1, full authored WIR2, SGN2 and TEX2 as one transaction.
It rejects a missing/inconsistent directory or material reference and
closes newly opened handles on failure. The direct Windows D3D9 probe
uses this path with --direct10/--direct11 --authored. It is independent
of the compiled shader program bank and does not enable game Draw.
Per-payload digest verification remains in Acquire. It is not a whole
archive checksum performed at runtime, nor is it proof of shader parity.

Actual local independent corpus verification: TEX1 and authenticated
TEX2 directory (341840 bytes, SHA256
1e174b26cd42dc08af39c1627efb84b5cb948346998c17e62a4dbba7577dadbb)
contain 1328 and 5341 distinct IDs, disjoint union exactly equals the
6669 IDs of the authenticated SGN2. All 42357 counted references
(5996 distinct IDs) in 11622 original authored material rows resolve.
All 53 HDX1 records match their per-DDS SHA and satisfy the existing
base-generation identity/dimension conditions. Rechecked the entire
Category 10 TEXTURES ARC SHA. Only TEX2 directory was read in this
pass; its entire payload was independently verified in earlier saved
checkpoint. No new original game extraction, texture recompression
or resource ID substitution.

Exact portable coverage helper and regression compiled and executed
under GCC and Clang strict C++20 and UBSan. Actual four source banks
were independently parsed into lightweight test records; full counts
and six negative tests passed. Tested Git blobs
c3e44ed418bb774d31815bdbf627c3d077ea9676 and
7d1ddf565073ee6a651260af62b937cd554d972c. Windows-specific open/probe
not built or exercised. No new geometry or destruction closures.
No changes to accepted resources, game profile, or Release workflow.
