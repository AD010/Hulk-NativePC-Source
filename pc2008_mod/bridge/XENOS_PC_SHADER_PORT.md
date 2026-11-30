# Offline Xenos pixel shader port to original PC D3D9 (experimental)
The existing HulkPC.asi pixel shader cache consumes native SM2/SM3 binaries.
XenosRecomp generates modern HLSL, not directly usable by D3D9. This new
adapter lowers a strictly limited pixel shader subset of the upstream
non-SPIR-V emitted dialect: matching float4 and 2D sampler bindings,
single color output, supported interpolators, zero-offset 2D fetches
and finite literal float4 definitions. It calls the real local FXC
compiler and requires matching original shader model, CTAB register/type
reflection and exact DCL instruction tokens before normalizing the
compiled CTAB to the original metadata for the runtime cache gate.
No claim of semantic equivalence, shader coverage or visual parity.

Use the private original PC shader (e.g. captured by existing
CaptureOriginalPixelShaders), and XenosRecomp output for an independently
verified matching effect/technique. XenosRecomp command:
    XenosRecomp shader.xenos.bin generated.hlsl shader_common.h
Then:
    python port_xenos_ps.py --pc-bin original.bin --generated-hlsl generated.hlsl --fxc C:\SDK\fxc.exe --out C:\Game\HulkBridge\shaders
The output must be outside the source repository. No copyrighted input
or generated shader code belongs in Git. EnableExperimentalPixelShaderCache
remains off by default. A port that cannot compile or match the PC
contract must not replace the original. Dynamic flow, arrays, complex
CTAB types/defaults, cube/depth, nonzero offsets and missing resource
bindings are not implemented. Missing rendering passes need engine code.

References: https://github.com/hedge-dev/XenosRecomp ;
https://learn.microsoft.com/en-us/windows/win32/direct3dtools/dx-graphics-tools-fxc-syntax .
Four local synthetic Python tests passed (lowering, texture fetch,
contract normalization and malformed input). Actual original shader
inputs, FXC, game and GPU were unavailable in this session; no actual
Xbox shader compiled, installed or visually validated. No workflow or
native_port change.

## Original PC runtime HLSL compilation

The main HulkPC.asi (not the obsolete HulkShader.asi) now optionally compiles
an adapted local PS_<original SHA256>.hlsl with system D3DCompiler 47 if no
compatible precompiled cache entry is present. It uses the original shader
model, compares original DCL and leaf CTAB name/register/type bindings,
restores the original CTAB bytes and retains the game's original object if
compilation or native device creation fails. Success/failure is cached per
original shader identity for the current process. Unsupported CTAB layouts
fail closed. Requires both EnableExperimentalPixelShaderCache and
EnableExperimentalHlslCompile. No shader includes, no compiler DLL from
the game directory, no per-draw compilation. Batch converter stages adapted
HLSL privately in hlsl_candidates, not the runtime folder. This is not
proof of visual equivalence or a SM3 vertex/pixel migration. Added portable
normalization regression cases, not run: compute environment returns ClientError.
Win32 build, real D3DCompiler execution and actual game remain unverified.
