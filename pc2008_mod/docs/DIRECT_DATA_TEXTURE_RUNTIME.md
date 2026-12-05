# Original PC direct Data texture archive admission

Existing WorldTextureArchive only accepted HulkBridge/Data and the
three redirected index identities. The original direct-Data port must
read Data/TEXTURES.ARC with independently pinned HulkBridge/SM3 banks,
not a second resource tree. OpenDirect now accepts explicit 10 or 11,
and the common path selects the exact texture archive and catalog
identity. Redirected 8/9/10 behavior retained, 11 rejected in redirect
mode. Additional bound check rejects catalog extents after the ARC
footer. Existing read-lock, per-DDS SHA, source HD override and full
material catalog checks retained. The owner-only Windows probe accepts
--direct10 or --direct11 with the game/staging root, optionally
--authored. No new live draw caller or default activation.

Actual saved original files: authenticated complete Category 10
index and private 181 index; 7305 texture rows equal byte for byte.
Only Models, QuickDatas and Havoks groups differ. Recovered the
existing compacted Category 9/10/11 TEX1 catalog using all six saved
TEXTURES.ARC parts, original WIR1, actual Category 10 index and the
existing typed catalog algorithm. Whole archive 1461133856 bytes
SHA256 0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c.
All 1328 selected TXFL identities, DDS extents, formats and mip
sizes checked, all payload SHA values computed. Result 79736 bytes
SHA256 fd058d5e16f133b995bac366828e35c5d94681ff8db090f9fa9e39ca90115b3c
exact prior catalog pin. Saved to private Library; do not regenerate.
No Xbox original archive extraction or image recompression.

New portable selector and test actually compiled and executed with
GCC and Clang C++20 -O2 -Wall -Wextra -Werror -fsanitize=undefined
-fno-sanitize-recover=all. Each passed 128 selection cases and
256 invalid index identity cases. Local tested Git blobs
643fc368330168de12341dfa96382920b58eb63a and
06523dcfe42776bbe17a7994a2467462df9c3453. The canonical builder
extends existing generation pins, but full repository CLI and
Windows archive/probe are not yet executed. This resource admission
does not establish live SM3, light/sampler state, skinning, physics
or more than 181/818 direct destruction closure. No resource
generation, default profile or Release workflow change.
