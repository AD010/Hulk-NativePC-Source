# Xenia Edge scaling fix: owner gameplay evidence, 2026-12-09

The owner reported the USA patch appeared to work, then explicitly reported success with the Europe version and provided a 2048x1280 screenshot of the original 3D main menu. Screenshot SHA-256: 0ef3caae65e781d1d5caa3de8179df111c39a54bdb8d3788c060fa9815a70708. Visible geometry and clothing have no obvious coarse pixel grid in this frame. Exact internal scale, active option, log confirmation and open-world comparison are not provided. The two delivered TOMLs enable the PPGamma bypass by default; the DOF-only alternate is disabled. This is positive owner-reported evidence, not proof that all rendering defects or aliasing are resolved.

| Build | Module hash | PPC site | Original | Replacement |
|---|---|---|---|---|
| USA base, 000E457A | D2F027CE1E332463 | 826374D8 | 41820258 | 48000258 |
| USA base | same | 82637730 | 556B0631 | 716B0180 |
| EU TU1, 2BA1D2F6 | D6E5815C664D1B7E | 82662EC8 | 41820258 | 48000258 |
| EU TU1 | same | 82663120 | 556B0631 | 716B0180 |

The first replacement unconditionally branches to the existing PPGamma dispatch. The second tests flag mask 0x180, preserving the condition that at least one final-pass flag is set. Alternate DOF-only branches (not owner-tested separately): USA 82637584, EU TU1 82662F74, original 4182010C, replacement 4800010C. Do not combine modes. USA original XEX SHA-256 346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0. EU TU1 reconstructed image SHA-256 ddfd359182cfe6eb9b99ba5ddf12918ed3f54dc0ddc7bbf169a8d23a8567b807. No game binary, shader bytes or screenshot included.

This localizes a useful differential to the original final postprocessing path; it does not yet isolate DOF, tone mapping, bloom, sample coordinates, texture filtering, or resolve semantics. Bypassing tone mapping/bloom/DOF can change artistic appearance. Preserve original effects for the eventual full-quality fix. A quarter-size bloom buffer is not inherently a defect; it must not quantize the full-resolution scene sample.

Validation: compare identical 1x, 2x and 3x main menu and city scenes, original vs DOF-only vs gamma bypass; capture scene color before final pass, sampled resources including physical sizes and fetch filters, and final color before presentation. Check geometric edges separately from postprocess pixel grid. Preserve lighting, UI, water and TU1 behavior. Never call this a full renderer/bridge fix on the basis of this one screenshot.

## NativePC application

Use the exact USA guest branch pair as a diagnostic reference only. Verify actual generated owner and translated flags/CR state before introducing a gated codegen or runtime variant. In the independent renderer compare the PPToneBloomDOF pass (effect 0xab8cc705, see DECOMP_RESUME.md) against PPGamma, tracing main scene vs reduced intermediate images and native physical dimensions. Correct actual sampled-resource binding and sampling math without global half-texel changes or disabling all postprocessing. Do not replace working native rendering with the emulation path. No production code or build configuration is modified by this evidence record.
