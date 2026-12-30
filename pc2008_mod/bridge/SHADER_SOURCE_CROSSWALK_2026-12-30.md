# PC D3D9 / Xbox 360 ShaderEffect source crosswalk — 2026-12-30

## Scope and method

The metadata-only auditor is `tools/audit_shader_source_crosswalk.py`; synthetic regression coverage is `tests/test_shader_source_crosswalk.py`. The PC and Xbox source formats are parsed independently, with source SHA pins, sorted index IDs, index/ARC extent agreement, resource-name CRC checks, and the distinct directory timestamp widths enforced. PC embedded shaders are scanned with `d3d9_programs.py` using bounded D3D9 token/comment/CTAB parsing. Xbox pixel programs are counted only when the existing strict `port_xenos_ps.xenos_reflection` validator accepts the Xenos container and its CTAB/register contract.

No copyrighted shader bytes or archives are copied into this repository. The tool emits names, counts, hashes, extents, and interpretation limits only. It does not compile a shader, create a D3D9 device, bind a material, issue a draw, or claim visual parity.

## Authenticated inputs

| Input | SHA-256 | Role |
|---|---|---|
| Original PC `indexPC.ind` | `3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a` | Little-endian, 52 category blocks |
| Original PC `SHADEREF(1).ARC` | `6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396` | PC D3D9 ShaderEffects, little-endian footer, 8-byte timestamps |
| Original Xbox `indexXBOX360.ind` | `46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820` | Big-endian index, 52 category blocks |
| Original Xbox `SHADEREF.ARC` | `c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd` | Xenos ShaderEffects, big-endian footer, 12-byte timestamps |

The leading ARC directory pointer is little-endian on both source families; the directory count/records and timestamp layout are platform-specific. The two ARC footer encodings must not be treated as interchangeable.

## Measured result

| Source | ShaderEffect records | Vertex programs | Pixel programs |
|---|---:|---:|---:|
| Original PC D3D9 | 36 | 98 | 98 |
| Original Xbox 360 | 233 | Not established by this PS-only scan | 614 CTAB-validated Xenos PS containers |

The Xbox archive contains 2,597 raw occurrences of the Xenos container marker. That is **not** the number of validated shaders. Only 614 containers pass the strict Xenos envelope, CTAB, and register/binding reader used by the existing bounded converter.

The PC inventory contains 196 original D3D9 programs, all Shader Model 2.0 in this source set (98 VS + 98 PS); the audited set contains no PC SM3 program. These original PC binaries are already in the target D3D9 bytecode family and should be preserved as the compatibility baseline rather than pointlessly retranslated from Xenos.

## Shared resource-name crosswalk

Seven effect names occur in both indexes. Six contain programs; their normalized names and CRC32 resource IDs agree, and the count of validated Xbox PS containers equals the original PC PS variant count:

| Effect | Resource CRC | PC VS | PC PS | Validated Xbox PS |
|---|---:|---:|---:|---:|
| crimoviedecode | `1FA58AE4` | 1 | 1 | 1 |
| Font | `E601E566` | 1 | 1 | 1 |
| Renderer | `37AA3DD0` | 1 | 1 | 1 |
| Ribbon | `01E1C422` | 3 | 3 | 3 |
| ScreenRect | `4FD7B844` | 1 | 1 | 1 |
| TexturedRect | `9DA7A534` | 1 | 1 | 1 |

The seventh shared entry, `Shared` (`E374333D`), has no embedded PC VS/PS programs and no validated Xbox PS container; it is an empty shared effect record, not a shader match.

Aggregate crosswalk: **6 program-bearing shared effects, 8 PC PS programs with 8 validated Xbox PS containers of matching count, 29 PC-only effect names, 226 Xbox-only effect names**. The eight matching PS counts are only candidate pairings by resource identity and variant count. They do not establish matching instructions, constants, sampler state, interpolator declarations, alpha behavior, VS linkage, render targets, or image output. No Xenos VS crosswalk is claimed.

## Consequences for the low-end D3D9 path

1. Keep the original PC D3D9 SM2 bytecode and its native ShaderEffect/pass ordering as the first compatibility path. Preserve the original index/ARC resource identity.
2. Treat the six shared program-bearing effects as bounded candidates for deeper Xenos-to-D3D9 PS parity work. Before any override is enabled, compare the original PC CTAB, Xenos CTAB, generated HLSL, FXC output, declarations, constants, samplers, texture fetch semantics, alpha behavior, and a real draw/readback against the matching original effect.
3. Do not use the 29 PC-only effects as Xenos port targets: there is no same-name Xbox record in this index. Their original PC D3D9 programs are the relevant source.
4. Do not count the 226 Xbox-only effects as PC game requirements. A cross-platform effect-name intersection is not a completeness metric.
5. The private SM3 bank workflow remains a separate candidate-generation/staging path. Its current reports explicitly keep `runtime_verified=false` and `installation_approved=false`; this crosswalk does not change those gates.

## Later experimental translation frontier — Advance499 (2026-12-10)

The later private Advance498/499 shader handoff supersedes the early 614-container-only snapshot for conversion progress, while leaving the original-source crosswalk above valid. Its final experimental bank reports:

| Stage | Accepted | Source total | Remaining |
|---|---:|---:|---:|
| Xenos VS lowering | 2,574 | 2,597 | 23 |
| Xenos PS lowering | 1,800 | 2,597 | 797 |
| VS/PS interface-screened pairs | 1,788 | 2,597 | 809 |

Advance499 added bounded predicated VS lowering (11 structurally lowered; five passed preliminary screening, one survived independent 128-trial screening) and KILLGT PS lowering (10 admitted programs, with 1,280 finite software comparisons and 30 negative mutations). Existing accepted mappings were preserved byte-for-byte in the saved replay. The 23 remaining VS and 797 remaining PS still have unresolved numerical, control-flow, output, declaration, temporary, or instruction-budget failures; see the private handoff's first-failure census before selecting another lowering.

The experimental ARC/IND stage reached 60 effects after appending DistantWater, OceanTrail, Rope and Ocean. Original x86 loader/codec readback round-tripped 60/60 effects; the group inputs were synthetic and Direct3D COM calls were intercepted. Four role-based render-state calls still need verification, group2 is unresolved, and FlatShadow/GroundFogPlane/Distortion/VolumePointLightOutside still need source-correct RenderPixelOffset generation. ToneMap has zero passes and is not counted as converted.

**None of these numbers is a retail or GPU-validated result.** Advance499 did not modify the active Advance485 ARC/IND/ASI pins; there was no D3D9 device test, 9800 GT test, Windows game run, ASI update, installation approval, or gameplay image comparison. Keep original PC SM2.0 bytecode as the low-end compatibility baseline and keep generated Xenos-to-SM3 candidates isolated until real source material, render-state, sampler/filter, shader execution and visual readback are verified. Do not use the 2,574/2,597 and 1,800/2,597 counts as proof that a complete D3D9 renderer or complete PC effect bank exists.

## Validation

The synthetic tests cover: PC/Xbox index byte order, 8-byte versus 12-byte ARC timestamps, bounded D3D9 program scanning, strict Xenos CTAB acceptance/rejection, platform-only records, and a shared empty effect. The test is included in the existing PC2008 bridge test discovery (`python -m unittest discover -s pc2008_mod/bridge/tests -p 'test_*.py' -v`).

The real-source audit was locally run against the four SHA-pinned inputs listed above. This is a reproducible source-identity and metadata result, not a live Windows/9800 GT test or a completed NativePC renderer.
