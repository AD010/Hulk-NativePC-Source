# Project GAMMA shader identity crosswalk — 2026-12-18

## Question

Project GAMMA's ReXGlue DXBC translator contains one pixel-shader specialization guarded by:

~~~cpp
current_shader().ucode_data_hash() == 0x5C116C0F3A34DE24ull
~~~

The change affects the resolution-scaled UV phase for a four-pixel coordinate permutation. It is not a general shader fix, not a post-process and not automatically relevant to NativePC's physical-resolution Vulkan path.

The only safe way to decide whether this is the same source program as one in Hulk's USA shader bank is to reproduce the exact hash input used by Xenia/ReXGlue and compare it against the original authenticated USA shader containers.

## Hash contract

Source-level cross-check:

- Xenia Canary PipelineCache::LoadShader computes XXH3_64bits over the supplied microcode byte range.
- The Xenia D3D12 shader object defaults its source endianness to std::endian::big; it hashes the source bytes before the later source-to-host conversion.
- The XenosRecomp shader-container reader exposes a physical shader offset and byte size separate from its virtual container header.

Therefore, the crosswalk hashes only the shader's physical instruction bytes in their original guest big-endian byte order. It does not hash the entire .xenos.bin file, the virtual header, the metadata tables, or a host-endian byte-swapped instruction array.

This distinction matters: the pre-existing gpu::Hash64 used by NativePC is not the XXH3-64 identity used by the Gamma/Xenia code path.

## Tool added on this branch

ci/audit_hulk_gamma_shader_match.py reads the private manifest.json and Xenos/<container-sha256>.xenos.bin files produced by the existing Hulk shader-effect extraction tool. It:

- verifies each container's manifest byte count and whole-container SHA-256;
- checks the Xenos ShaderContainer signature and its virtual/physical bounds;
- reads the shader record's physicalOffset and size;
- verifies that the manifest stage agrees with the container stage;
- hashes the physical instruction bytes using XXH3-64, seed zero;
- retains every effect/offset reference, even when multiple effects reuse one physical container;
- reports unique microcode separately from the number of matching container/effect records;
- emits only hashes, metadata and status, never microcode bytes.

The default target is GAMMA's 0x5C116C0F3A34DE24. The tool's status does not authorize a renderer patch: the JSON explicitly sets runtime_patch_admission to not_authorized_by_this_offline_match.

## How to run when the private source export is available

~~~powershell
py -3 -m pip install -r ci/requirements-gamma-shader-audit.txt
py -3 ci/audit_hulk_gamma_shader_match.py --self-test --manifest "D:\private\HulkUSA\shader_effect_bank\manifest.json"
py -3 -m unittest discover -s ci -p "test_audit_hulk_gamma_shader_match.py"
~~~

The manifest must be the private output from the existing extraction tool and its Xenos subdirectory must contain the corresponding raw containers. Public AOT shader-bank files and shader names are not a substitute for these original source containers.

## Confirmed result — supersedes the earlier pending status

The exact USA-source crosswalk was completed on 2026-12-18. The authenticated USA archive SHA-256 is c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd; its manifest contains all 5,194 original containers (2,597 VS + 2,597 PS), and every container byte count and SHA-256 passed. Exactly one physical pixel microcode range matches Gamma's XXH3-64 value 0x5C116C0F3A34DE24. Its full ShaderContainer SHA-256 is 9189f057a672211f8ff13b22c99f5c4a18b52699b8914f3e698a33a885cd9f8c, the microcode is 168 bytes, and the owning effect is 0x4EB3ED3C at source-relative offset 436.

The same source identity resolves through HEORMAT2 to pass 0 and vertex source container 2bcad7c5b33a78c80433c4eb386ce0b619510f0c81f005afe70b1f15ea20073e. Both the VS and PS have existing AOT SPIR-V records in the complete 5,194-module HEORSPV1 bank, and both modules pass SPIR-V validation for Vulkan 1.2. The exact paired module identities, original virtual-header index entries, and transfer decision are recorded in HULK_GAMMA_SHADER_USA_PAIR_AUDIT_2026-12-18.md.

An independent end-to-end verifier is now available as ci/audit_hulk_gamma_spirv_pair.py. It validates the exact USA archive, all source container digests and stage counts, the physical microcode XXH3 match, the original virtual-shader identity entries, the EoR effect/pass mapping, and the exact SPIR-V module hashes. It emits metadata only and does not output private shader bytes.

The earlier statement below that the match was not run is historical and superseded by this confirmed result. The unit tests for the standalone initial crosswalk parser remain distinct from the actual full-bank verifier; the latter has been executed successfully against the authenticated local binaries.

## Current result and limits

The parser and tests have been added on this research branch. The Python xxhash==3.5.0 dependency is pinned in ci/requirements-gamma-shader-audit.txt; the test set includes XXH3 known-answer vectors, source-container integrity, guest-endian hashing, metadata-only changes, repeated effect references, collision/ambiguity handling, invalid physical ranges and wrong-stage handling.

The initial synthetic unit-test suite for audit_hulk_gamma_shader_match.py was not executed in this local environment because the Python xxhash module is absent. However, the full original-source and AOT-pair audit was executed successfully using the authenticated private USA archive and AOT bank with the system libxxhash implementation; see the confirmed result above. The four unit tests for the standalone SPIR-V variant transform also pass.

Even if a pixel-shader match is found, a code change would still require a captured failing NativePC frame, source-container SHA-256, render-target format/sample count, viewport/scissor, texture-fetch mapping and a differential Vulkan image test. The GAMMA specialization also depends on its resolution-scaled renderer mode; it must not be copied to the native-resolution path solely on hash identity.

## Transfer decision

- The source shader identity and original VS/PS pair are confirmed; the corresponding NativePC AOT SPIR-V modules already exist.
- GAMMA's floor-after-resolution-scale and zero-phase branches have been translated into isolated SPIR-V candidates and validated with spirv-val for Vulkan 1.2. Their binaries remain private and are not included in the public repository.
- Do not alter production SPIR-V until a captured native Vulkan frame proves a coordinate-lattice defect and a before/after image comparison supports the correction. NativePC's one-source-pixel-per-host-pixel presentation contract makes GAMMA's scaled-resolution patch inapplicable to the normal 1:1 path.
- Do not import GAMMA's D3D12/Xenos shared-memory resolve cache, guest EDRAM address logic, HLSL 720p reconstruction/upscaler, ReXGlue or Xenos runtime.
