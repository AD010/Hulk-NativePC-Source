# Destruction dependency graph — archived 818-chain frontier

**Scope:** the separate PC2008/D3D9 asset-recovery track. This is not the NativePC x64 runtime and must not be used as an x64 ABI or runtime-completion metric.

## Best available saved checkpoint

The newest saved detailed candidate set found in Library is `breakable_specular413_candidate`, with the separate model-owner capture `breakable_alias_owner413`. Treat this as an archived research checkpoint, not as proof that the game has been tested with it.

| Measure | Saved value | Meaning |
|---|---:|---|
| Total dependency chains | 818 | Graph scope |
| Closed records in the 413 candidate | 413 | Source/model/QuickData/ownership evidence per candidate rules |
| Remaining records | 405 | Still not directly closed |
| Remaining model references | 638 | Distinct unresolved model references in the candidate report |
| New model records in the 413 delta | 53 | Added from authenticated source records |
| New QuickData records | 24 | QD additions/replacements under source comparison |
| New geometry in the delta | 237 meshes; 29,357 vertices; 64,416 indices | Parsed geometry, not live rendering |
| New collision blocks | 47 | Parsed collision structures, not Havok runtime proof |

The independent 413 binding audit reports:
- `closed=413`;
- `qd_match=333`;
- `model_havok_match=320`;
- `new_source_model_havok_match=24`;
- `datasets=995`;
- `embedded_records=31,979`;
- 19 newly shared `PclEffects` references and 26 `Sounds` references.

The separate alias-owner capture contains 750 model rows: 630 direct model owners, 120 aliases and 4 collision-only records, across 3,043 mesh rows. It found 215 embedded model copies and zero embedded mismatches in that audit. These are different counters from the 413/818 dependency closure and must not be added together.

## Evidence limits

The candidate and independent binding audit both explicitly report:
- `runtime_verified=false`;
- `game_verified=false`;
- `source_shader_execution_verified=false`;
- `installation_approved=false`;
- owner replacement remains disabled.

Therefore 413/818 is **not** a claim of 413 playable destruction cases. It is a bounded dependency/source reconstruction result. Material projection, source effect identity, owner banks, QuickData references, Havok bytes, and runtime execution remain separate proof layers.

## Later research state: Advance499 (2026-12-10)

The 413 checkpoint above is now a historical baseline, not the latest saved PC2008 engineering state. The later private Advance498/499 handoff reports **458/818 graph closures**, **360 remaining graph dependencies**, and **577 missing HD model IDs**. These are three different measures: the 577 model dependencies are not interchangeable with the 360 open graph records. Advance499 made no graph-closure increase and added no new model or Havok closure evidence.

Advance499 remains an additive engineering checkpoint, **not an installable mod**. The active retail Advance485 ARC/IND and ASI pins were unchanged. Its measurable additions were:

- Experimental shader-bank coverage reached **2,574/2,597 VS**, **1,800/2,597 PS**, and **1,788/2,597 interface-screened pairs**. The remaining first-failure census was 23 VS and 797 PS; the software comparisons screened finite input domains and did not validate GPU rounding, derivatives, NaN/Inf behavior, or actual D3D9 output.
- Four effects — DistantWater, OceanTrail, Rope and Ocean — were appended to an experimental ARC/IND candidate, bringing that experimental set to 60 effects and passing the original x86 loader/codec byte-roundtrip for 60/60. Group data was synthetic and Direct3D COM calls were intercepted. Four role-based deferred render-state calls still require proof; group2 and RenderPixelOffset paths remain unresolved.
- The original sampler address-component path was compared over 512 synthetic cases against an independent bitfield expression. This does not validate the separate filter path on a real device.
- The saved reports explicitly state no real GPU validation, no Windows/game run, no GitHub/CI job, no new ASI pin, no installation approval and no graph closure increase. Havok evidence is carried forward from an earlier checkpoint, not newly rerun in Advance499.

Consequently, **458/818 is the latest saved graph number found, not a claim of 458 working in-game destruction cases**. The four staged effects and shader translation counts are experimental candidates, not an updated retail archive. The remaining 360 graph records, 577 missing HD model IDs, material/mesh bindings, Havok ownership, RenderPixelOffset, group2, missing engine code in ASI, and a coherent final ARC/IND/ASI package remain open.

## Later isolated Hulkbuster candidate (supersedes the old 0dca625c TODO)

A later private checkpoint contains an isolated candidate for the former `0dca625c` frontier item. It maps source model `0dca625c` to candidate alias `77546f51`, and remaps four stage QDs to that model plus skeleton alias `9916f278`. The four QD records are 336 bytes each in `HQDDEL1.bin`; bank SHA-256 is `84b62d8870c8115c64e0b4000ef339458597c57bb6ddcc28722390329a8156cb`. Their typed fields are pinned at QD offsets 188 (model), 116 (skeleton), and 136 (animation). QD IDs: `310d77d0`, `7cc5d6db`, `f9118df6`, `fa51a475`.

The matching model candidate has 3 meshes, 6,175 vertices and 18,138 indices; its source-to-candidate payload hashes are preserved in the private report. It has 6 retail UV1 layout witnesses (6,005 vertices), palette lengths 31/31/2 and required texture `5a61c73a`. The saved model report explicitly labels the result `legacy_projection_only=true` and `rig_verified=false`.

A separate real-level staging pass produced four candidate archive outputs (`179fbec6`, `b6f0bcb8`, `bd709c6d`, `ccde4300`) and reports seven QD copies plus inserted resources: 4 Skeletons, 5 Havoks, 6 Models and 5 Animations. Their output SHA-256 values now have a public, metadata-only verifier at `pc2008_mod/bridge/tools/audit_hulkbuster_candidate.py`; synthetic regression tests are in `pc2008_mod/bridge/tests/test_audit_hulkbuster_candidate.py`. On the saved private files the verifier passed all four QD payloads, all four level-file hashes and the candidate model hash. The 13 synthetic verifier tests also passed locally.

**This does not increment the 413 closure count.** The QD and level reports state `latest_archive_integrated=false` and `runtime_verified=false`; the model report states `rig_verified=false`, `runtime_verified=false` and `legacy_projection_only=true`. The level candidate still carries `popup_legacy_flag=true`. These are verified isolated artifacts, not installed resource archives or confirmed in-game breakage. Keep this candidate separate from the 413/818 counters until the native archive/index composition, exact Havok/MOPP/skeleton ownership and live rig lifetime are independently proven, followed by original-game execution.

## Next frontier from the saved report

The historical 413 frontier ranked `0dca625c` as the last missing model authority for four chains, with `60cd3ae6` and `dabaec09` affecting two chains each. The former now has an isolated model/QD/level candidate described above, but is **not closed** because its rig and latest-archive/runtime gates remain false. Re-audit the four affected chains against this candidate first; do not count them closed from the owner alias or QD delta alone. Then continue with `dabaec09` and the remaining frontier only after checking exact source model records, surface/material classes, QuickData, Havok/MOPP and skeleton rig ownership. Require bounded record extents, no index collision, round-trip index/ARC reconstruction, unchanged prior bytes and independent source/native comparisons before advancing the closure count.

## Reproducibility and source separation

The supporting evidence is retained in the private PC2008 research Library folders `breakable_specular413_candidate`, `breakable_alias_owner413`, and `frontier413_historical`. Keep the raw source/Xbox archives, reconstructed resource payloads, executable and derived copyrighted bytes out of the public source repository. This public note records only counters, hashes/IDs already used as resource identities, and interpretation limits.

PC2008 remains a separate 32-bit/D3D9 bridge. Its dependency graph may inform the NativePC asset/runtime port, but its x86 addresses, ABI, pointer sizes and injected ASI code must not be copied into the standalone x64 NativePC runtime.
