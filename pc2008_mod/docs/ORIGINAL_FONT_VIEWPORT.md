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

## Partial original shader rectangles (2026-12-03)

Reopened the exact private original PC ShaderEffects archive. ScreenRect
and Renderer share a 300-byte VS, but their PS programs differ (620 and
176 bytes respectively). TexturedRect and crimoviedecode share a 240-byte
VS, but their PS programs differ (708 and 200 bytes). Only the exact
ScreenRect and TexturedRect shader pairs are eligible. Source ScreenRect
maps normalized XY to clip space; TexturedRect consumes clip XY directly.
Both use the independent c0 pixel offset. The shader pair hashes contain
no redistributed game bytecode.

The existing scoped viewport path is reused for the separately opt-in
ExperimentalCenterShaderRects setting. Requires original POSITION0
FLOAT3/FLOAT4 declaration, two UP triangles forming a planar axis-aligned
partial quad, no full-width/height bars, full depth-disabled backbuffer,
no partial scissor and safe single-threaded state-block ownership. The
index range and shared diagonal must be valid. Non-UP draws and unknown
pairs remain untouched. Synthetic geometry/pair test executed with ASan
and UBSan; actual game draw-path coverage and menu hit testing remain
unverified. Default is off; the explicit experimental HorPlus preset opts in.
