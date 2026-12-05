# Current EoR decompilation continuation point — 2026-12-05

Start here after a chat context limit. Fetch current main first. Do not
start the extraction or reverse engineering from scratch. Preserve both
NativePC and PC2008 bridge changes, including newer parallel commits.

The persistent private checkpoint index is in AD010/hulk-cloud:
[DECOMP_RESUME.md](https://github.com/AD010/hulk-cloud/blob/main/research/2026-12-04/pc_usa_vm/DECOMP_RESUME.md).
It was committed at 99dc0e1335f7c3aa8c46fc703b2f17344465683f. Follow its
Library archive path and hashes. The private archive includes 110 files,
the authenticated mapped USA image, recovered class tables, source,
compiled objects, previous tests and deduplicated matching ledger.
The private checkpoint is not a game Release and must not be published.

## Exact matching ledger

| Platform | Examined unique bodies | Matched | Nonmatching |
|---|---:|---:|---:|
| PC | 1528 | 1189 | 339 |
| USA | 859 | 820 | 39 |
| Total | 2387 | 2009 | 378 |

This is a scoped census, not total decompilation coverage. PC matches
combine two optimization variants; USA PPC32 objects are simple body
witnesses, not a complete Xbox ABI or linked XEX. A new 62-body field
pass yielded 23 exact matches, with 39 remaining nonmatching. Mutation
of one compiled instruction reduced the exact count by one.
The source and reports are in the private archive and reproducible
with hulk-cloud commit e44180ef28cc5e95549d514d8b238cd99cc80d17.

The recovered SharedAnimManager 32-bit layout witness is now in
eor_original_layouts32.h: both original allocations are 20 bytes,
vptr +0 and two 8-byte subobjects +4 and +12. Both original factory
callbacks initialize those subobjects. The layout asserts compiled
on i686 Windows, big-endian PPC32, and x86-64. Field semantics and
destructor bodies are not yet recovered.

Compiler evidence from PE optional headers: both linker version 8.0.
PC lacks a Rich header; USA has validated checksum a82ed992 and
C++ product 006e with build identifiers 2909, 5603, 6251, 6502.
Known identifier mapping suggests VC++ 14.0 family (see
https://gist.github.com/skochinsky/07c8e95e33d9429d81a75622b5d24c8b).
No exact original compiler binary, per-TU flags or link order claimed.

Next: use existing nonmatching_queue.csv, recover SharedAnimManager
subobject and destructor semantics, continue small original bodies
with verified class ownership and full machine-body comparison.
Read previous reports HULK_EOR_MATCHING_BASELINE_2026-12-05.md and
HULK_EOR_MATCHING_LAYOUTS_2026-12-05.md for context. Avoid rescanning
unless input hash is wrong or a new question requires it.
Update the private checkpoint and this pointer with actual results
before reaching another chat limit. Do not use generated original
instructions as recovered C++ or count identified addresses as matches.
No Release workflow changes or new Windows validation in this pass.
