# Original shader fetch filter requirements and bounded native sampler verification

Reused authenticated USA index/SHADEREF/MAT1, mapped executable and PC
HULK.EXE. No original extraction. Shader descriptor supplies actual
code offset and length within physical segment, not the whole segment.
Some pixel containers have 64-byte prefixes and trailing non-code.
Control flow pairs and fetch fields checked against public references:
https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/ucode.h
https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/xenos.h
No emulator runtime dependency. Earliest nonempty execution clause
bounds packed CF; scan conditional clauses too. Reject invalid bounds
and conflicting instruction types. All 5194 programs parsed: 7867
vertex fetches, 4773 PS texture fetches, one VS texture fetch, seven
special operations (3 getWeights, 2 setGradH, 2 setGradV). 4761 PS
fetches inherit filter fields, 12 force point min/mag/mip (four per
pass in 13fb7dc8/ce8975b8/d6f16287 ordinal0, logical PS1).
Single VS fetch constant16 corresponds to logical VS0. All pass
texture masks agree with MAT1 after stage mapping. 264 passes
excluded from simple-state gate for non-2D/LOD/gradient/bias/
offset/special or VS texture use. Static census, not execution proof.

Original PC table 85d390 and 005dec37..005dece1 setter verified
against exact executable, USA 82675e00..82675f14 and source
8287dad0/8287dc60/8287dee0 setters pinned. PC seven preset rows
confirmed; candidate mapping only non-anisotropic 0..3. Source
clamp 0/1 -> wrap/mirror native 1/2. Anisotropic presets 4..6
rejected because original hardware setters consult format-dependent
table. Forced point accepted only for non-anisotropic source state.
No full hardware fetch parity claim.

HSM3SFP1 62344 bytes SHA256
683e10a10d0c5120cef3290c79b77d7e0e720490cff70279eb8f722ab6561f04.
Three replay outputs identical. Catalog checks MAT1 masks and counts.
ResolveSimpleSourceSamplers returns seven mapped fields, not all 13.
VerifySimpleSourceSamplerInputs checks caller's actual logical state
arrays before acquisition. NativeShaderBank explicit SHA-verified
catalog load and reset with base/material bank changes. Optional
strict authored execution argument checks source override witnesses
and native fields; previous path unchanged without argument. Other
state/shader/texture/Draw witnesses required. No live caller yet.

GCC/Clang C++20 strict warnings UBSan actual original corpus:
2333 eligible default-state passes,264 excluded,3097 PS routes,
zero logical state conflicts,21679 changed fields and 2597 invalid
source masks rejected per compiler; 28 public preset/address cases
including rejected anisotropic presets. Harness uses exact existing
MaterialRuns parser prefix, not full Windows headers. ASI/D3D9/
gameplay unverified. No new closures, 336/818, 482 records,814 models.
Generation16/OWN9 unchanged, no workflow/ZIP changes.
