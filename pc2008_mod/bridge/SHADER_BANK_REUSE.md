# Private shader-bank reuse (2026-11-30)

Both retained archives were reopened:
- Hulk_EoR_Original_AOT_SourceBank_PRIVATE.zip: all 5,194 Xenos entries checked against their individual SHA-256 values.
- Hulk_USA_EoR_Vulkan_AOT_2026-11-22_PRIVATE.zip: all 5,194 SPIR-V entries present with correct magic. No HLSL sources in this ZIP.

The actual PC SHADEREF and PC index were reopened; PC shader instruction lengths were used to extract exact bytecode identities. Named CTAB types and register counts match for eleven possible pixel shader pairs (six ambiguous Ribbon combinations, five effects with one shader per stage on both sides). No matched vertex pair with the strict equal named CTAB type condition. Unique stage is NOT proof of live effect pass correspondence.

First unique candidates: Renderer, Font, crimoviedecode, ScreenRect, TexturedRect. Renderer, Font and crimoviedecode already have equivalent basic PC color/sample operations; porting those alone is not a world graphics enhancement. The five private source containers were prepared for a local HLSL export helper; no game bytecode in Git. ScreenRect and TexturedRect need real float3 CTAB vectors for SceneExposure and SceneDesaturation; console c21/c22 become PC c1/c2. The port adapter now accepts float3 only when all body uses explicitly select xyz/rgb components; unsupported fourth-component use is refused. Real FXC/XenosRecomp not executable in current Linux session. Windows build and new lowering not tested. No workflow/native_port change.

SPIR-V may also be inspected via SPIRV-Cross SM3, but separate sampler/image resources and constants require adaptation, and original PC SM2/DCL contract still applies.
