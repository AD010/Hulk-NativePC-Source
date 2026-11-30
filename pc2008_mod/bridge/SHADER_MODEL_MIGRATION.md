# Shader Model migration

The shipped PC shaders are SM2. Xenos is a console-specific SM3 superset,
not PC D3D10. D3D9 accepts SM3, not SM4/DXBC. DXVK does not change this
input API. For features beyond D3D9 use a distinct modern render pass,
with explicitly validated shared resources, depth, state and reset lifecycle.

port_xenos_ps.py --probe-sm3 compiles the bounded existing Xenos HLSL subset
with FXC ps_3_0. It checks the compiled shader version and named constant
ABI without copying the original SM2 metadata onto it. Its output is
isolated under sm3_research/SM3_CANDIDATE_*.ps30, never the live ASI
PS_<hash>.bin override. It is a compilation candidate, not a working
shader-pair promotion. The existing original-profile path stays unchanged.
Neither an SM3 compiler result nor CreatePixelShader success proves the
matching vertex stage, interpolators, material render states or appearance.

Use the private original Xenos bank, not the already compiled SPIR-V as
D3D9 bytecode. XenosRecomp handles GPU instructions; XenonRecomp handles
PowerPC CPU instructions. For missing EoR functions (world lighting,
streaming, Havok, object damage) use CPU recomp output as a reference and
port the needed logic into the x86 game ABI, not a guest CPU loop.
The project already has a pinned XenosRecomp checkout/patch bootstrap
under ci/hulk_eor_bootstrap_xenosrecomp.py for the separate Xbox renderer.
A new public fork is not required for a pinned checkout and isolated patches.
No native_port or workflow changes.

Compiler execution not verified in current Linux session: no FXC or
XenosRecomp binary, and network clone is unavailable there. No real shader
is claimed compiled or installed by this change.
