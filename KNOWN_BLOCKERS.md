# Known blockers and unverified acceptance gates

**Snapshot:** 2026-12-21. This list is conservative. Re-check source, private checkpoints and current run evidence before modifying anything; do not assume every older blocker is still present unchanged.

## NativePC XEX recomp / EoR Vulkan

- A successful Windows build and source-free ZIP do not yet establish a complete authentic EoR in-game frame or a playable retail runtime.
- The complete Draw/material/shader/texture/depth/blend/resolve/Present path must be demonstrated with authentic game resources and a captured scene.
- Transitional guest/runtime dependencies and XDK service boundaries require source-level inventory and replacement/verification. Do not assume build success proves they are gone.
- Native Havok world/solver/root-thread TLS integration remains unverified in the December 21 provider research notes.
- PC-native menu, keyboard/mouse, display/Alt+Tab, audio, saves and final dependency/package acceptance must be tested as actual integrated game behavior, not inferred from source or tests.
- The earlier Vulkan `VK_ERROR_INCOMPATIBLE_DRIVER`, shader rejection, black-screen/partial-title and render-target issues are historical reports. Verify whether each reproduces on the exact current build before treating it as an active defect.

## Original PC2008 bridge

- This is a separate Win32/x86/D3D9 product path. Offline resource cataloging, archive matching and candidate conversions do not equal a live asset replacement.
- Verify Xbox-derived model, texture, material, shader, Havok and effect integration in the actual PC executable without mixing incompatible formats or ABIs.
- Keep PC keyboard/mouse prompts and PC runtime behavior. Do not inject PPC/XDK layouts or raw Xenos shaders into the x86 process.
- The PC bridge resume and private archive inventory are authoritative for current per-resource progress; older counters are not current completion percentages.

## Decompilation and matching

- No defensible overall decompilation completion percentage is established here.
- Function-level evidence must be tied to USA addresses, exact image identity, ABI/data-flow and regression/integration tests.
- Static analysis and synthetic probes are not substitutes for game-runtime integration.

## Release acceptance

No final acceptance claim until the exact package is audited for runtime dependencies and proprietary inputs, then launched and validated in authentic gameplay across rendering, input/menu, display, physics, audio, saves and stability.
