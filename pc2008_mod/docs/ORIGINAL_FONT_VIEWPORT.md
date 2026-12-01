# Original PC Font shader viewport experiment (2026-12-01)

The owner's private PC SHADEREF(1).ARC matched SHA256
6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396.
All 98 original VS programs were enumerated by D3D9 token lengths.
Exactly one has SHA256 9fbf5ecc75924160204d24fb0ebe9811f435af7a27131c9808c6da8a1240d655:
Font, 376 bytes, vs_2_0. CTAB declares c0 RenderPixelOffset; the program
uses normalized XY to clip-space and adds c0.xy times w. ScreenRect and
Renderer share another VS, so no generic RenderPixelOffset-based changes.

The opt-in exact Font identity path covers all four direct D3D9 draw
entry points; ordinary draw calls remain unchanged. It requires a full
backbuffer viewport, no depth/scissor, and a non-multithreaded device.
The viewport is centered at 4:3 for each eligible draw. The horizontal
pixel correction is rescaled to the new viewport width; both viewport
and constant are restored after the draw. This is not a full HUD mapper.
Unknown shader identity, state/driver failures and protected HUD default
disable the experiment. A portable test of the viewport geometry and
pixel-offset math passed (9 assertions); full Win32 build and GPU
acceptance are still required. The source contains no game bytecode.

Reference: https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3ddevice9-setviewport
