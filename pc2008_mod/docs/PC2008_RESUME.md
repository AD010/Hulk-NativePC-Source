> **Cross-project continuity:** read [HULK_CONTINUITY_INDEX.md](../../HULK_CONTINUITY_INDEX.md) first. This dated public file is a pointer, not the newest complete PC2008 state. The current private continuation is `AD010/hulk-cloud/main/research/2026-12-05/pc2008/PC2008_RESUME.md`; as of 2026-12-12 its latest recorded section is `tank403`. Do not restart extraction or use older counters where superseded.

# PC2008 continuation checkpoint — 2026-12-05

Read this before starting any new PC2008 chat or agent session. Fetch actual
HEAD and recent diffs for both workstreams. Do not restart extraction, recreate
existing banks, discard matching evidence or reset main.

Private current checkpoint:
[PC2008_RESUME.md](https://github.com/AD010/hulk-cloud/blob/main/research/2026-12-05/pc2008/PC2008_RESUME.md),
updated at d80dc1bdaa5f36d6b50b71c4eaa2ef14eca2d7ac.
It contains the owner-only Library paths, file IDs, exact SHA-256,
source-generation distinctions and missing assets. Prefer any later verified
checkpoint. Original game files and checkpoint contents remain private.

The geometry directory and full 198593434-byte payload are now persisted
in Library, not only a transient workspace. 17143 meshes from 4174 models.
There is a separate private 29-file research checkpoint with exact source,
fixtures and reports, plus a 61-entry inventory of the earlier workspace.
Do not re-extract the original Xbox or PC archives to restore these files.
Use tools/resume_pc2008.py after verifying the private inventory SHA and
checkpoint archive SHA against the private resume document. It hashes
existing files and restores only missing research/geometry files into a
private workspace. It never overwrites a newer or mismatched file. Missing
original assets must be obtained from existing Library/Drive/runner copies,
not reconstructed automatically. Local test executables are intentionally
not in the checkpoint; rebuild them from preserved source if needed.

Local evidence: all 61 existing files matched the manifest; empty-workspace
restore produced 31 files (29 research + 2 geometry) with no mismatches;
the other 30 original/archive and local-test-binary entries were reported
missing, not synthesized. Six Python tests passed (restore, preserve newer
file, corrupt payload, traversal, duplicate manifest, directory symlink).
Ten saved GCC/Clang regression executables reran successfully including
the entire original geometry corpus. No fresh full Windows ASI compilation
or runtime proof. Last successful Windows run remains #344 at
47c95760242722d4f77507995c429d2ffa996e24.

## Reuse the parallel matching work

Read native_port/analysis/DECOMP_RESUME.md and the private pointer linked
there. It includes the original mapped USA image and matching ledger
(2015 exact bodies / 2399 examined at checkpoint 03, not total coverage),
verified 32-bit layouts, SharedAnimManager and subsequent changes.
Do not apply PPC offsets blindly to the PC executable. Use original x86
witnesses for the mod. Follow the newest parallel commits, not just this
dated snapshot.

## Next runtime gates

| System | Existing evidence | Still required |
|---|---|---|
| Direct copy-in | stage_pc_copyin.py; Category 10 pins and direct owner selector | Complete ARC/IND recovered; compiled ASI install and gameplay validation remain |
| SM3 | 2597 source passes; native bank readers; descriptor correction and shared texture routes | Verified original live owner, shader technique, full source bindings, actual world Draw |
| Geometry | 17143 meshes; HSM3GIX1, GeometryArchive; 657 original mesh crosswalk candidates | Active original owner and authenticated rigid upload/Draw |
| Skinning | 733 nonempty bone palettes | Exact original bone matrix producer and shader binding |
| Lighting | PC group-2 layout recovered | Xbox 34-slot light producer and actual shadow/lighting paths |
| Clouds/post | Existing source effects and sky resources | Authentic passes with real render targets and state |
| Particles/Havok | Prior converted resource generations | Native game instantiation and behavioral parity |
| Destruction | 818 decoded; 162 direct closures | 656 remaining, 1154 absent model IDs, actual gameplay |

Do not report offline decoding as runtime completion. Preserve Category 10,
one manual Release workflow, no game ZIP without owner approval. Update
the private inventory and this pointer at each material milestone and
before context exhaustion; retain earlier files and newer parallel commits.

## Complete resource recovery — latest update

All 13 exact Category 10 files (2,097,665,696 bytes) restored and verified
against the existing pinned staging table, all 12 ARC directories checked.
All 12 changed index groups retain the original PC IDs. The 60 previously
verified HD RGB candidates and their 145 embedded occurrences in 41
datasets were reproduced exactly; no additional model conversion claimed.
All needed resource bytes are persisted in the private Library, with
exact part hashes and locations in the private continuation manifest.
HSM3SGN2 (6669 source signs) and HSM3TEX2 (5341 supplemental DDS, 927135896
bytes) also restored with exact prior SHA pins and uploaded. Use the new
tools/restore_split_bank.py with the trusted whole SHA and byte count
to reassemble the saved parts without regenerating any textures. Actual
full-corpus restoration of TEX2, TEXTURES and DATASETS passed all three
whole SHA checks; five synthetic restoration/rejection checks passed.
The script requires Python 3.11+ and a destination supporting hard links.

The compiled SM3 program/ABI ZIPs and native GNV1 are confirmed by the
private release metadata but their bytes have not been recovered locally
in this update. Restore them through the authorized existing runner.
No new Windows or gameplay validation. The resource generation is
complete; it does not mean all Xbox systems or 818 destruction records
are working in the original PC game. Closure remains 162/818.

## Superseding continuation baseline — 2026-12-07

Read the latest private checkpoint before work, not the historical counts
above. Latest documented destruction candidate: 818/818 offline physical
dependency graphs, 447/818 direct resource chains, 360/818 source
Model/Havok chains; source commit e1728e7658af, 812 visible owners / 3302
meshes plus four meshless authorities. This is not live gameplay proof.
The older 413 candidate and its 750-owner bank are historical only.
Do not rerun historical frontier or projection audits as current progress.
See the new mandatory reuse-first rule in CLAUDE.md. Use the existing
private reports and identify the exact missing latest bytes before any
targeted recovery. Keep Release workflow untouched.

## 2026-12-20 — first source-gated rigid Xbox geometry draw path

Public main now contains an opt-in rigid-geometry replacement in the **original Windows x86 PC runtime**, separate from native_port/recompiler and all XEXRecomp work.

Initial source milestone commit: 7e34f9ce106b965eac0470c8b3a3c1658e92f751; subsequent commits harden owner locking, D3D9 COM teardown, and bound the cache.

New source:
- pc2008_mod/src/Sm3RigidGeometryGate.h
- pc2008_mod/tests/test_sm3_rigid_geometry_gate.cpp
- pc2008_mod/docs/RIGID_GEOMETRY_RUNTIME_REPLACEMENT.md

Modified:
- Sm3OriginalModelOwnerHook.h
- Sm3OriginalDrawHook.h
- HulkPC.cpp
- pc2008_mod/CMakeLists.txt

Activation is deliberately **off by default**. The only opt-in is [Graphics] ExperimentalRigidGeometryReplacement=1 in the user's HulkPC.ini. Do not enable it in a distributed configuration until a clean Windows x86 ASI build and live gameplay validation have passed.

The new path is only for indexed D3DPT_TRIANGLELIST calls with base/min/start all zero. It requires a unique live PC mesh owner, revalidation of the actual PC model, agreement between the original PC surface crosswalk and full PC-to-Xbox mesh crosswalk, matching topology/model/ordinals/keys/classes, live PC factory witness, live PC material + route snapshots, and matching authored Xbox material. GeometryArchive::UploadRigid performs its own source checks and rejects non-zero skinning palettes. The D3D9 vertex declaration is derived from the actual current original PC vertex shader; shader digest is part of the cache identity.

Only rigid vertex/index geometry and its declaration are replaced. Original PC vertex/pixel shaders, effects, material constants, textures, menu, input, save paths and game loop are retained. Unknown/ambiguous/skinned/unsupported resources fall back to the original PC Draw. A full D3DSBT_ALL state block wraps the replacement; failed state restoration disables the path and aborts the current Draw rather than using an unknown D3D9 state.

The D3D9 cache is bounded to eight entries. It is detached before child COM Release, cleared in a second pass to tolerate re-entrant Release hooks, and cleared before device Release and Reset.

The pure evidence-gate regression was compiled and run under GCC 14.2 and Clang 17 with -std=c++20 -O2 -Wall -Wextra -Werror. **No Windows/MSVC x86 ASI build, no runtime vtable validation, no live scene, visual acceptance or mission regression has been performed.** Do not mark the bridge or remaster complete. Keep the option off.

Next exact work:
1. Obtain a clean Windows x86/MSVC build of the ASI using the existing workflow/toolchain; repair only diagnostics from that build.
2. Run the original PC game with the option off first and confirm no regression in startup, title, loading, gameplay, save and device reset.
3. Enable the option on a private test generation and capture whether any original PC Draw reaches the replacement. Confirm the exact model/mesh/effect and state restoration from the log and a visual frame. Keep unsupported Draws on the original path.
4. Expand coverage only after exact per-owner/per-shader matches: next is independently proven skinned/bone-matrix producer, not a guessed palette mapping.
5. Keep the private geometry banks and source assets private. No new workflow, branch, release or game ZIP without owner approval.


## 2026-12-21 — Retail rigid Draw call-contract hardening

Public `main` commit: `b7b9aafacc3899887c8c193a9c66a7e6736b32b7`.

The source-gated rigid geometry path now carries the actual indexed D3D9 draw parameters
through `RigidIndexedDrawContract`. Both the outer `TryDraw` hook and the inner
`TryDrawRigidGeometry` owner check the same contract: indexed triangle list, zero base,
minimum and start indices, plus nonzero triangle and vertex counts. No new model or
shader family was enabled, and the default-off activation policy is unchanged.

The new portable regression passed with GCC 14.2 and Clang 17 under C++20 strict warnings.
No Windows x86 build or live game run was available in this session, so the ASI candidate
is still not installation-certified. The remaining first gate is a clean existing
Windows/MSVC Win32 build; the following gate is private-copy original-game testing with
the option disabled first, then opt-in live D3D9 capture and visual/state verification.
