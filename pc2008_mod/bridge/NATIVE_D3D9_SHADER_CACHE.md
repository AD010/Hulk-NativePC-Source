# Native D3D9 shader cache (2026-12-01)

Original PC SHADEREF(1).ARC SHA-256 6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396 contains 196 compiler creator strings Microsoft (R) HLSL Shader Compiler 9.19.949.1104. The final code must be native legacy D3D9 token bytecode, not DXIL or SPIR-V. Microsoft FXC or D3DCompiler_47 is the compiler for legacy profiles. DXC is Shader Model 6+.

HulkPC.asi now has a separate opt-in vertex cache/capture alongside the existing pixel cache. Files use HulkBridge/shaders/VS_<SHA256 of original PC shader>.bin and PS_<SHA256>.bin. Exact original profile, CTAB and DCL are required; no automatic SM3 promotion. The original D3D9 object is retained if native creation fails. The original Font viewport hook keeps its original shader when enabled. Both new INI switches default to zero. No second ASI or change to recomp/native_port or Release workflow.

The existing Xenos PS adapter and five verified source pairs remain the offline conversion path. Original CTAB normalization retains the original creator string and default metadata: it is not evidence of the version of FXC actually used. No compiler string is fabricated. VS capture and loading do not translate Xbox VS; the full VS translator and verified VS/PS pair migration remain missing. No real Xenos shader compiled or installed in this change; Win32 build and game acceptance pending.
