# NativePC resource export checkpoint — 2026-12-28

This checkpoint supersedes the older statement below that full USA model/texture export had not been executed. It records offline conversion and validation only; it does **not** claim a playable game, a NativePC game EXE, or a live gameplay frame.

## Pinned source inputs

All inputs were recovered from the existing Library and used in place; extraction did not restart the source investigation.

| Input | SHA-256 |
|---|---|
| `indexXBOX360.ind` | `46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820` |
| `MODELS.ARC` | `dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c` |
| `TEXTURES.ARC` | `fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e` |
| `TEXSTREA.ARC` | `4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229` |

The texture-stream archive was reconstructed from the already supplied two-part `TEXSTREA.7z` input. No source XEX re-extraction was required.

## Converted NativePC packages

The pinned exporter binaries came from Actions artifact `hulk-nativepc-linux-exporters-7a41b31d583a37b4eb6082673e651682ca378045.zip`. The exporter C++ source and package reader at that artifact revision were compared with current `main`; the corresponding source blobs are identical.

- `models.hpk` — SHA-256 `c5350926249cee046bf2d5a1b4bd5814145f8be59818a65062b4f2c723398e91`; 3,806 geometry-bearing model records, 11,597 surfaces, 17,140 meshes, 2,522,989 vertices, 5,815,287 indices. The other 368 index entries were classified as having no indexed render geometry; there were no failed model exports.
- `textures.hpk` — SHA-256 `5ab8773dde6477bdf96df258a6e3abeb68de16004212a30b6aa566245c3dac70`; all 6,669 indexed textures, 43,471 DDS subresources and 1,451,355,572 DDS payload bytes; no failed texture exports.

The exact `hulk_verify_native_pc_packages models.hpk textures.hpk` result was PASS. It reported 42,357 surface texture candidates and **zero missing texture candidates**. The package verifier was run again after staging the files in the expected NativePC runtime directory.

## AOT Vulkan shader package

The existing offline AOT bank and sidecars were reused; shader extraction/conversion was not repeated.

- `hulk_shader_bank.bin` — SHA-256 `994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20`; 5,194 SPIR-V modules, comprising 2,597 vertex and 2,597 pixel modules.
- `HEORMAT2.bin` — 231 effects and 2,597 ordered source VS/PS pairs.
- `HEORREF1.bin` — 5,194 source/stage reflection records.
- `HEORSMP1.bin` — 8,308 sampler records covering 5,194 unique shader identities.

Every pair was cross-checked against the exact source digest and stage in the SPIR-V bank, reflection and sampler catalogs. All 5,194 modules passed `spirv-val --target-env vulkan1.1` (0 failures). This proves module/catalog structural validity; it does not prove that all live game Draws select and bind the correct PSO/material.

## Current install layout and runtime boundary

The staged data root follows `NativePcGameDataCatalog` exactly:

- `models.hpk`
- `textures.hpk`
- `eor_offline/hulk_shader_bank.bin`
- `eor_offline/HEORMAT2.bin`
- `eor_offline/HEORREF1.bin`
- `eor_offline/HEORSMP1.bin`

The runtime catalog consumes normalized HPK packages and AOT sidecars; the original IND/ARC/TEXSTREA files are conversion inputs, not required by this package loader. The staged directory contains no XEX, PPC image, `default.xex`, or Xbox system DLL.

The binary payloads are not committed to this public repository. A local data manifest contains their exact sizes and SHA-256 values. Library upload was attempted but rejected because the Library storage quota is full; no existing Library item was deleted or overwritten.

## Current source/build state and remaining blockers

- Source implementation baseline at export verification was `0a2647091bc77d1892cd4ab423387c4e8dee8daf`, which contains the selector-7 CPU dispatcher integration from the source-verified Havok CPU task subtype-7 route through the existing `0x829161F0` translation. That route has a regression test through the actual CPU dispatcher.
- Existing Win32/Vulkan host, native resource/GPU libraries and their CI tests build successfully on the preceding source revision. The combined Actions workflow #1376 reports failure because its separate XEXRecomp QA job fails; the NativePC job itself passed. The current workflow commit restores manual-only triggering, so that result must not be attributed to a new build of `0a264709`.
- There is still no standalone NativePC `incredible_hulk.exe` target, native `WinMain`, gameplay lifecycle/message loop, independent native scene/world-to-Draw producer, or first authentic gameplay Present.
- `NativePcGameRuntime` is a package/resource and Vulkan residency composition root. Its own source comment explicitly excludes game simulation, scene/material selection and the final frame loop.
- The existing AOT Draw bridge validates source Draw/material/texture provenance, but it still consumes XDK-captured draw records; it is not an independent PC-native game scene producer.
- Only the already supported Havok worker CPU subtypes are connected in the current dispatcher; the remaining USA worker handlers and their transitive helper graph, full hkpWorld/solver/collision/destruction, animation, game UI/input, audio, save/load, and end-to-end gameplay remain unfinished.
- No final standalone Win64 PE has been built, audited for imports/embedded guest code, or launched through actual gameplay.

Do not describe the validated data packages or host-library CI as a finished native port. The game executable and independent gameplay/Draw path remain the product-critical blockers.
