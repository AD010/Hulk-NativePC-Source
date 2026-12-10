# Xenos cube texture gamma correction — 2026-12-10

## Root cause

The production SPIR-V lowering in `src/eor_spirv_cube_gamma.h` implemented the
piecewise Xenos gamma-to-linear transfer with three sign/threshold errors:

- the segment offsets for the 64, 96 and 192 byte thresholds were positive,
  while the Xenos reference uses -64, -256 and -1024;
- the quantization correction was subtracted, while the reference adds the
  truncated `linear * scale` term;
- segment selection used strict greater-than instead of greater-than-or-equal.

For the upper segment, the incorrect form could produce values above 1.0
before the render-target clamp. That explains a plausible bright/washed-out
result; it is not a diagnosis of all unrelated geometry, lighting, LOD or
post-processing defects.

## Corrected transfer

For normalized gamma input `g`, first clamp to [0,1]. Select:

| Input interval | Multiplier | Offset |
|---|---:|---:|
| g < 64/255 | 1 | 0 |
| 64/255 <= g < 96/255 | 2 | -64 |
| 96/255 <= g < 192/255 | 4 | -256 |
| 192/255 <= g | 8 | -1024 |

Then compute `linear = g * 255 * multiplier + offset`,
add `trunc(linear * multiplier / 1024)`, and divide by 1023.
This matches the piecewise reference function `PWLGammaToLinear` in
[Xenia's xenos.cc](https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/xenos.cc).

## Scope preserved

- The original USA shader bank remains immutable.
- The correction remains a post-filter RGB transform only for explicitly
  authenticated cube texture fetch slots whose Xenos sign field is gamma.
- Alpha is passed through unchanged.
- No global swapchain gamma, saturation multiplier, or display-space filter
  is introduced.
- The existing tone/bloom/DOF and half-texel specializations are not altered.

## Regression gates

- `xenos_cube_gamma_curve`: all 256 byte values must be finite, monotonic,
  and in [0,1], with exact checks at 0, 64/255, 96/255, 192/255 and 1.
- `original_shader_bank_spirv_val`: validates the complete 5,194-module
  USA bank and all 248 cube-gamma shader variants with SPIRV-Tools.
- A Windows RTX hardware capture of the same menu and gameplay viewpoints is
  still required to confirm the visible improvement. Unit/SPIR-V tests do
  not replace a real game-frame comparison.
