# Native tone composite half-texel correction (USA base)

Scope: native Diligent Vulkan final composite, not a guest patch, shader replacement,
resolution workaround, or proof of complete visual correctness.

The supplied Xenia USA and EU TU1 gamma-bypass patches isolate the final composite
but discard bloom, tone mapping and DOF. The EU base scale-specific patches instead
change half-texel constants. These are distinct experiments; do not combine them.
USA base mapped image SHA-256: aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
USA original SHADEREF.ARC SHA-256: c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd.
Released shader bank SHA-256: 994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20.

Original USA PPC: 82637504 checks flag 0x800; the path beginning at 8263750C
loads the Source0 wrapper from r31+0x464 and its dimensions, and uses the
0.5f constant loaded at 8263753C. Calls at 82637650 and 82637720 write
SourceParams[0] through 8268B0E0. The shader object's SourceParams index
is resolved by its constructor at 8268C274..8268C294. The original texture
binder 8268B040 binds the same wrapper as Source0Map.

The two original pairs in eor_original_tone_texel.h identify PPToneBloom
(effect c934f7f6) and PPToneBloomDOF (effect ab8cc705), pass zero. The
original CTAB records map Source0Map to s0 and SourceParams to c21 (one
float4 for tone, three for DOF). In both released SPIR-V modules c21.xy is
added to the UV of the s0 sample. Preserve c21.zw, c22/c23 and every other
register, original shaders, auxiliary images and their filtering.

Native correction applies only to a verified completed color Resolve and
exact pair, with matching live owner and fetch dimensions, Direct256 ABI,
and both captured half-texel components equal to the original formula.
The replacement is (0.5 / native texture width, 0.5 / native texture height).
No inferred desktop dimensions; unscaled, zero-offset and unverified cases
retain the original constants. Source ownership is not inferred from size.

Source tests cover both exact pairs, all logical widths 1..8192 with
complementary heights, 1x/2x/3x and nonuniform 2560x1600 scaling, missing
proofs, incorrect identities, invalid dimensions and original zero/NaN
values. The private-bank test checks real pair and SPIR-V access-chain
identity using the pixel constant block. The vertex analysis default is
unchanged. Private shader/image bytes are not included.

Actual Windows runtime validation still required: compare unscaled and
scaled frames before/after the final pass, identical menu and city camera,
retain bloom/DOF and tone mapping, and inspect texture ownership and
native extents. This correction alone does not establish the cause of
all pixel-grid, black-surface, orange-sky, water or shadow artifacts.

## 2026-12-10: independent physical-grid correction for PPSwizzleMSAA4x

The USA registry allocation sequence at 825DDB60..825DDC54 creates the
full-size source (registry+0x7c) and quarter-width/quarter-height source
(+0x80). The registry selector at 825DE168 selects these as slots 4/5;
82637BEC/82637C00 assign the corresponding wrappers. The original tone
pass binds full-size Source0Map and reduced Source3Map, so increasing the
DOF source to full size indiscriminately is not equivalent to the game.

The original texture binder at 8268B040 writes the reciprocal dimensions
and dimensions via 825F6BB8/8268B0D0. The constant at 82000428 is 1.0f;
8268C368..8268C378 resolves Source0TexelSize into the shader object.
PPSwizzleMSAA4x (4eb3ed3c, pass 0) binds its two sources at original
call sites 826389DC/826389F0 and 82638B58/82638B6C, also
8263C790/8263C7A8 and 8263C95C/8263C974. Original CTAB binds s0/s1
and c21. The exact scalar PS in the authenticated bank uses physical
FragCoord minus 0.5, absolute value and a period-four permutation
(0,+1,-1,0), multiplies by c21.xy, adds interpolated UV, and samples both
2D images at the same coordinate. Source1 red is exported as depth.
At 2x a logical reciprocal gives offsets (0,+2,-2,0) in physical pixels,
which is not the original adjacent-pixel permutation.

The native draw adapts only c21.xy for the exact shader pair and verified
completed, distinct resolved images matching both logical and physical
full-target extents. It requires a full native viewport and Direct256,
matching captured fetch sizes and the original (1/w,1/h,w,h) register.
Both eventual texture bindings must match the inspected SRVs. The PS,
other constants, sampler state, color/depth output, tone mapping, bloom,
DOF and other effects are preserved. No generalized blur/downsample
radius adjustment is inferred from this result. Other image layouts and
unverified inputs are unchanged. Odd edge samples retain the original
sampler address mode; no guessed edge clamp is introduced.

Regression tests cover 8192 complementary logical extents at 1x/2x,
nonuniform, portrait, odd and large physical sizes, the actual period-four
sample displacement and inverse on complete pairs, and rejection of
mismatched owners, descriptors, fetch dimensions and register values.
The private-bank test verifies the exact pair, c21 read, two non-MS 2D
resources, shared sample coordinate, FragCoord and FragDepth. The two
modules pass spirv-val Vulkan 1.0. This identifies a real numerical error
under the admitted scaled layout, not proof of its frequency in live
frames or complete visual correctness. Windows Vulkan gameplay capture
is required to establish visible results; the prior gamma-bypass result
is not equivalent to retaining these effects.
