# PC2008 continuation checkpoint — 2026-12-05

Read this before starting any new PC2008 chat or agent session. Fetch actual
HEAD and recent diffs for both workstreams. Do not restart extraction, recreate
existing banks, discard matching evidence or reset main.

Private current checkpoint:
[PC2008_RESUME.md](https://github.com/AD010/hulk-cloud/blob/main/research/2026-12-05/pc2008/PC2008_RESUME.md),
recorded at 175d2e5f165831504ed22c46bbc48dbd0159b67c.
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
(2009 exact bodies / 2387 examined at that checkpoint, not total coverage),
verified 32-bit layouts, SharedAnimManager and subsequent changes.
Do not apply PPC offsets blindly to the PC executable. Use original x86
witnesses for the mod. Follow the newest parallel commits, not just this
dated snapshot.

## Next runtime gates

| System | Existing evidence | Still required |
|---|---|---|
| Direct copy-in | stage_pc_copyin.py; Category 10 pins and direct owner selector | Complete actual coherent ARC/IND + compiled ASI install |
| SM3 | 2597 source passes; native bank readers; descriptor correction and shared texture routes | Verified original live owner, shader technique, full source bindings, actual world Draw |
| Geometry | 17143 meshes; HSM3GIX1, GeometryArchive; 243 original mesh crosswalk candidates | Active original owner and authenticated rigid upload/Draw |
| Skinning | 733 nonempty bone palettes | Exact original bone matrix producer and shader binding |
| Lighting | PC group-2 layout recovered | Xbox 34-slot light producer and actual shadow/lighting paths |
| Clouds/post | Existing source effects and sky resources | Authentic passes with real render targets and state |
| Particles/Havok | Prior converted resource generations | Native game instantiation and behavioral parity |
| Destruction | 818 decoded; 162 direct closures | 656 remaining, 1154 absent model IDs, actual gameplay |

Do not report offline decoding as runtime completion. Preserve Category 10,
one manual Release workflow, no game ZIP without owner approval. Update
the private inventory and this pointer at each material milestone and
before context exhaustion; retain earlier files and newer parallel commits.
