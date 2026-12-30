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

## Next frontier from the saved report

The saved model-authority frontier ranks:
- `0dca625c` — last missing model authority for four chains;
- `60cd3ae6` and `dabaec09` — two chains each;
- the remaining listed candidates — one chain each.

Start with `0dca625c` only after checking its exact source model record, native projection, surfaces/materials, QuickData references, Havok owner/MOPP and every affected chain. Do not append an alias merely because the model hash appears in a candidate list. Require exact source identity, bounded record extents, no index collision, round-trip index/ARC reconstruction, unchanged prior bytes, and independent model/Havok/QuickData comparisons before advancing the closure count.

## Reproducibility and source separation

The supporting evidence is retained in the private PC2008 research Library folders `breakable_specular413_candidate`, `breakable_alias_owner413`, and `frontier413_historical`. Keep the raw source/Xbox archives, reconstructed resource payloads, executable and derived copyrighted bytes out of the public source repository. This public note records only counters, hashes/IDs already used as resource identities, and interpretation limits.

PC2008 remains a separate 32-bit/D3D9 bridge. Its dependency graph may inform the NativePC asset/runtime port, but its x86 addresses, ABI, pointer sizes and injected ASI code must not be copied into the standalone x64 NativePC runtime.
