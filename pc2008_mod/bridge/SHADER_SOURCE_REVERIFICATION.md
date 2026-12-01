# Source re-verification — 2026-11-30
Actual private Library files reopened and SHA-256 checked, not reconstructed
from old reports. PC index 3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a
matches SHADEREF(1).ARC 6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396
(directory 142395). The older Xbox index and pinned USA index(2).ind have
identical ShaderEffects groups (233 entries, end 5904392), both match
SHADEREF.ARC c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd.
SHADEREF(2).ARC end 4694244 does not match these indices.
All PC shaders: 98 VS2 and 98 PS2, scanned by instruction token lengths.
Seven shared effect IDs, only six contain shader code.
Renderer (37aa3dd0), the one PS on each side: PCFillColor float4 is PC c1
and Xenos c21, both have CTAB defaults. Font and crimoviedecode have s0
on both sides. Ribbon, ScreenRect and TexturedRect use float3 constants
and still need additional lowering; Ribbon includes a console variant
with extra scene samplers. These are not world material ports.
New adapter accepts actual Xenos container with --xbox-bin, verifies named
types, then maps source register to PC register. Original CTAB defaults
are preserved via normalization; default offsets must be in bounds.
No original shader data committed. Actual archive comparison performed;
updated adapter itself has not been run against generated HLSL or FXC.
No game shader compiled or installed. FXC and XenosRecomp executables
not available in this container. No native_port or workflow changes.

## Unified source mapping

Both the original PC shader mapper and the pinned five-pair candidate builder now use the same bounded SM2/SM3 token parser. It skips comment and instruction payloads rather than treating an embedded END-like DWORD as a program terminator. The mapper emits absolute ARC offsets and exact SHA256 names for the current HulkPC.asi PS cache, retaining legacy FNV/CRC names for older tooling. No VS replacement is claimed. Reference: https://learn.microsoft.com/en-us/windows-hardware/drivers/display/instruction-token . Added synthetic regressions; execution and original archive re-verification are pending while the compute container is unavailable.
