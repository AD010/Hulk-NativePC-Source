# Project GAMMA shader match and NativePC transfer decision — 2026-12-18

## Result

Project GAMMA's pixel-shader hash is now matched to one unique, authenticated shader in the original Hulk USA source archive and to the exact original EoR VS/PS pass pair. This closes the identity question; it does not mean the Gamma correction should be enabled in the production NativePC renderer.

## Authenticated USA source

- Original USA archive: SHADEREF.ARC
- Archive size: 5,913,920 bytes
- Archive SHA-256: c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd
- USA source index SHA-256: 46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820
- Effects: 233
- ShaderContainers: 5,194 (2,597 VS + 2,597 PS)
- All 5,194 extracted container byte counts and full-container SHA-256 values passed.
- No duplicate or ambiguous XXH3 match for 0x5C116C0F3A34DE24.

The hash contract is source-level verified against Xenia/ReXGlue: XXH3-64 is calculated over the physical shader instruction bytes in original guest big-endian byte order, before host-endian conversion. The ShaderContainer virtual header, tables and unrelated padding are excluded.

## Exact source match

| Field | Confirmed value |
|---|---|
| GAMMA/Xenia ucode_data_hash | 0x5C116C0F3A34DE24 |
| Source stage | Pixel shader |
| Full original USA ShaderContainer SHA-256 | 9189f057a672211f8ff13b22c99f5c4a18b52699b8914f3e698a33a885cd9f8c |
| Virtual header size | 416 bytes |
| Virtual header SHA-256 | ff9afac69bcbb44a7bbfcd3d293bb5570b5553a9cbafe3548e80deff00f826e0 |
| Physical microcode size | 168 bytes |
| Physical microcode SHA-256 | 3d9914164a809b7cd032440cbba8e2978aa2822ecd4feb66fdbe595f7d8c3ec5 |
| Original effect | 0x4EB3ED3C |
| Effect source relative offset | 436 |

This is an exact container identity and physical-microcode hash match, not a similarity match based on shader names or screenshots.

## Original EoR pairing and AOT SPIR-V

The HEORMAT2 catalog resolves the matched PS to one unique original pair:

- Effect: 0x4EB3ED3C
- Pass index: 0
- HEORMAT2 record index: 682
- VS source container SHA-256: 2bcad7c5b33a78c80433c4eb386ce0b619510f0c81f005afe70b1f15ea20073e
- PS source container SHA-256: 9189f057a672211f8ff13b22c99f5c4a18b52699b8914f3e698a33a885cd9f8c

Both source identities are also present in HEORVRT1:

- VS record 3952, virtual header 260 bytes, virtual-header SHA-256 c215d6c8f8a0827ee7eaaf44ca128fdc0560f3dd8871464098c86bcd11d28ff4.
- PS record 5190, virtual header 416 bytes, virtual-header SHA-256 ff9afac69bcbb44a7bbfcd3d293bb5570b5553a9cbafe3548e80deff00f826e0.

Both exact source containers already have compiled entries in the complete 5,194-record HEORSPV1 bank:

| Stage | Source SHA-256 | AOT record | SPIR-V words | Module SHA-256 |
|---|---|---:|---:|---|
| VS | 2bcad7c5b33a78c80433c4eb386ce0b619510f0c81f005afe70b1f15ea20073e | 857 | 446 | 2410efce18136b57f2f7bc30b5468974ff93e3c2ea8f1ddd1fc848dfce13f688 |
| PS | 9189f057a672211f8ff13b22c99f5c4a18b52699b8914f3e698a33a885cd9f8c | 2913 | 952 | 86ce38b8dc8ab65c904d6ab367f9f195c2f18a50d6695577bdea6441e6f7c946 |

The original pair is therefore present end-to-end: authenticated USA source → original effect/pass relation → immutable source identity → existing AOT Vulkan modules. The AOT modules passed spirv-val --target-env vulkan1.2.

## What the matched PS actually does

The PS disassembly contains the same coordinate permutation described in GAMMA's patch comment. The relevant native SPIR-V operations are:

1. Read gl_FragCoord.xy and subtract the half-pixel offset (0.5, 0.5).
2. Apply the front-face X sign.
3. Take absolute position, scale by 0.25, swap axes and apply Fract.
4. Multiply the phase by 4.
5. Apply the 1.5 threshold and the -3 offset to select the original four-pixel permutation.
6. Multiply by pixel constant register c21.xy, add original TEXCOORD0.xy, and sample two textures.

The SPIRV-Cross GLSL output exposes the same constants (1.5, 4, 0.25, -3), Fract operation and UV selection. This verifies that the paired NativePC AOT PS contains the source operation to which GAMMA's hash-guarded translator correction refers.

## Gamma operation translated into isolated Vulkan variants

The donor patch changes the generated DXBC param-gen coordinate only in its resolution-scaled path. Its OpRoundNI is the D3D floor-toward-negative-infinity operation, not round-to-nearest. The patch applies that floor after inverse draw-resolution scaling; its separate native-color experiment zeros the param-gen position phase.

A source-hash-locked experiment generator was added at ci/experiment_hulk_gamma_ps.py. It extracts only the matching PS record from a supplied private HEORSPV1 bank and builds two standalone candidate modules:

- gamma_floor_after_scale: multiply the source pixel coordinate by explicit inverse X/Y scale, then apply GLSL Floor before the front-face and four-pixel permutation math.
- gamma_zero_phase: replace the source coordinate phase with zero, matching GAMMA's GAMMA_NATIVE_COLOR experimental branch.

Each variant is assembled while preserving SPIR-V 1.0, then validated for Vulkan 1.2. The variants were generated and validated in the private research workspace:

| Candidate | Explicit scale X/Y | Bytes | SHA-256 | SPIR-V validation |
|---|---:|---:|---|---|
| Floor after scale | 1.5 / 1.5 | 3,904 | abfe1cd8d62505838b052efe3db100d067c7458c7e8e26edd9168cac98d58185 | PASS |
| Floor after scale | 2.0 / 2.22222222 | 3,904 | feb7e834e695c92b0a4fac9063143062dcf712e374ad37771f3802b9c466624f | PASS |
| Zero phase | either scale | 3,804 | ad8372f89f4fc1d2e9932e34b67bf8c05fcd9dd60ae94dd742013de97320c6d7 | PASS |

The 1.5/1.5 case mirrors GAMMA's documented 720p-to-1080p scale. The 2.0/2.2222 case is only a mathematical what-if based on 1280×720 versus 2560×1600; it is not asserted to be an internal scale actually used by NativePC. The candidate binaries and disassemblies remain outside the public repository.

Four unit tests for the source-locked transformation logic pass. Those tests validate exact SPIR-V instruction placement, zero-phase replacement, bad-scale rejection and refusal when the expected source layout changes.

## Why no production shader patch is being adopted yet

NativePC's independent presentation contract requires the source scene, destination rectangle and host backbuffer to represent the same full physical-pixel extent. The Vulkan host validates the scene extent against the live swapchain extent; a 720p scene stretched to a 2560×1600 buffer is explicitly rejected. This is different from GAMMA's resolution-scaled ReXGlue path, which is where the additional post-scale floor is inserted.

At a one-source-pixel-per-host-pixel scale, the current PS's gl_FragCoord.xy - 0.5 is already an integer pixel coordinate at the normal pixel-center sample position. A second floor at scale 1.0 is a no-op. Injecting the 1.5× or 2× corrections into the native full-resolution shader would deliberately quantize the effect onto a lower-resolution lattice and could reintroduce the softness or grid pattern the native-resolution contract is designed to avoid.

The zero-phase candidate also changes the original coordinate permutation and is not a generally safe correction. It must not be enabled merely because it assembles or validates.

Transfer decision: retain the exact source mapping and both experimental modules as reproducible diagnostic candidates; do not alter the production SPIR-V bank or runtime. Only reconsider the floor variant if a captured native frame demonstrates that the actual scene is rendered at a larger extent than the logical effect grid. Any such change still requires a frame capture, source draw identity, viewport/scissor and texture-fetch mapping, plus a before/after Vulkan image comparison in the real effect/pass.

## Reproduction commands

Run the source/pair audit with locally owned private inputs:

~~~powershell
py -3 ci/audit_hulk_gamma_spirv_pair.py --archive "D:\private\SHADEREF.ARC" --manifest "D:\private\shader_effect_bank\manifest.json" --virtual-index "D:\private\eor_offline\HEORVRT1.bin" --effect-catalog "D:\private\eor_offline\HEORMAT2.bin" --spirv-bank "D:\private\eor_offline\hulk_shader_bank.bin"
~~~

Generate private experiment outputs only, using Vulkan 1.2 validation tools:

~~~powershell
py -3 ci/experiment_hulk_gamma_ps.py --bank "D:\private\eor_offline\hulk_shader_bank.bin" --spirv-dis "C:\Tools\spirv-dis.exe" --spirv-as "C:\Tools\spirv-as.exe" --spirv-val "C:\Tools\spirv-val.exe" --output-dir "D:\private\gamma_variants" --scale-x 1.5 --scale-y 1.5
py -3 -m unittest discover -s ci -p "test_experiment_hulk_gamma_ps.py"
~~~

Neither tool alters main, the production AOT bank or the NativePC launch/runtime dependencies.
