# Category 10: combined HD and rigid-model generation

Category 10 combines the Category 9 texture/dataset tables with the Category 8 rigid-model/QuickData additions. Existing categories and defaults remain unchanged. The merged index preserves the existing model and QuickData offsets. All 13 staged files (2,097,665,696 bytes) were checked against pinned SHA-256 values, and all 12 ARC directories were read.

- Index SHA-256: `a5cfe50f121cc4513d940f712dc630527181b7967d9b4c8d8d36b5ba14b3dd8d` (381664 bytes).
- Models: `9d8ff4a0ad127b29f77fa7bc94b7514e22f160550d97583451b67424f42683b8` (2221 entries).
- QuickData: `a178b18ca3144d233748ad8c6864efca17dfa23446117a3b65501b4298f9c220` (2381 entries).
- Textures: `0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c` (7305 entries).
- Datasets: `f200719b6ae59e65578ca017c7a921e33eb92e84494f4f5eff9dda575537c4a3` (995 entries).

Independent local audit of the staged index and QuickData, using the previously adapted original typed codecs: 818 source breakable records round-tripped; 162 source and actual native direct dependency closures; 75 exact source conversions and 87 different retained PC payloads within that closed set. The remaining 656 records have 1192 missing model-reference occurrences covering 1154 unique missing model IDs; 150 records have just one missing model dependency. This is direct index closure, not transitive closure or a gameplay equivalence result. All 995 datasets (31550 embedded records) parsed against the combined index. Further exact material-route matching did not yield additional validated model conversions.

BridgeMap checked under GCC and Clang: 884736 combinations per compiler. Windows verification run [335](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/47431638852): ASI compilation, 34/34 tests, 7889 actual shader program analyses, 98/98 HAL pixel-shader creations. No in-game visual or Havok execution is claimed. Workflow restored to its prior manual configuration.

Source commits: `9be7849f8cfdd115c543cbfe4c8431883190e2c7` (merge index), `2bae9fc16f8b5928fdc440186c3ed7ad02e8fa65` (staging), `c9adae27d7a65d2f183e0c015bed5881654628b3` (bridge support), `1a2a79caa988d53094ffc744df4512604c9ca83d` (restore manual workflow).

Original Xbox lighting still needs the real producer: the literal x86 references to the 16 aligned cache addresses at 0x00888d08 through 0x00888d44 in the authenticated HULK.EXE are stores from parameter lookup, not evidence of actual light parameter values. Indirect references are not excluded. Use the existing Xbox shader registration audit rather than guessing material class mappings. Do not treat the seven-slot PC light block as the 34-slot Xbox block.

Staged binary game resources remain private in the local working container; the source tree does not include them. No gameplay release or installation was performed.
