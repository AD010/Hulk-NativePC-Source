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
