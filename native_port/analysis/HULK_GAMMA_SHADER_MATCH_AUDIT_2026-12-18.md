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

## Current result and limits

The parser and tests have been added on this research branch. The Python xxhash==3.5.0 dependency is pinned in ci/requirements-gamma-shader-audit.txt; the test set includes XXH3 known-answer vectors, source-container integrity, guest-endian hashing, metadata-only changes, repeated effect references, collision/ambiguity handling, invalid physical ranges and wrong-stage handling.

**The tests have not been executed in the present local environment** because the Python xxhash module is not installed there. The private USA raw shader-container export was also not available in the current working runtime, so the real Hulk-versus-GAMMA hash match has not been run. The result is therefore a reproducible audit tool, not a confirmed match.

Even if a pixel-shader match is found, a code change would still require a captured failing NativePC frame, source-container SHA-256, render-target format/sample count, viewport/scissor, texture-fetch mapping and a differential Vulkan image test. The GAMMA specialization also depends on its resolution-scaled renderer mode; it must not be copied to the native-resolution path solely on hash identity.

## Transfer decision

- Keep GAMMA's grid/UV correction as a donor hypothesis, not a NativePC patch.
- Do not import its D3D12/Xenos shared-memory resolve cache, guest EDRAM address logic, HLSL 720p reconstruction/upscaler, ReXGlue or Xenos runtime.
- Use the crosswalk only to determine whether the exact original microcode appears in the authenticated Hulk USA source set.
- If there is no match, close this lead rather than forcing a similar-looking shader correction.
