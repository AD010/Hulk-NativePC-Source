# Hulk — NativePC and direct XEXRecomp development (source-only workspace)

This public repository contains project source code and build scripts, not game data.

**The Incredible Hulk (2008)** is owned by its respective rights holders. No Xbox 360 `default.xex`, XEXP Title Update, ARC/IND files, game assets, decrypted PPC images, or generated guest-code output may be committed here.

The legacy ReXGlue/NativeXRenderer host work is based on the [TekRantGaming community project](https://github.com/TekRantGaming/incredible-hulk-recompiled) (MIT license). The primary migration target uses the separately pinned [TGP482 Xbox360XEXRecomp SDK](https://github.com/TGP482/Xbox360XEXRecomp). See `LICENSE`, `native_port/LICENSE` and `xexrecomp_port/LICENSE.upstream.txt`; preserve all upstream notices.

## Manual Windows Release

The **single** Windows GitHub Actions workflow is manual-only. Its default target is the current best visual NativePC baseline (`xbox_nativepc_legacy`, ReXGlue/NativeXRenderer with the accumulated EoR/Vulkan work). The independent XEXRecomp path remains an optional compile-QA migration target until it proves equal-or-better image output, menus and gameplay. The original USA XEX stays in the private input repository; XEXRecomp compile-QA packages and raw logs are delivered only to the owner-private `hulk-cloud` release. Compile QA is not gameplay or release certification.

## Repository layout

| Directory | Purpose |
| --- | --- |
| [xexrecomp_port/](xexrecomp_port/) | Independent XEXRecomp migration candidate: PPC/VMX128 codegen, XDK 6534 profile, Windows runtime and private compile-QA target; not yet visual/gameplay-equivalent |
| [native_port/](native_port/) | Current best visual NativePC baseline: accumulated EoR asset, NativeXRenderer/Vulkan, resolve, gamma, spatial-AA, menu and reverse-engineering work; retain until a replacement is demonstrably no worse |
| [pc2008_mod/](pc2008_mod/) | Separate Win32 Direct3D 9 modification for the original PC release |
| [ci/](ci/) | Build-time transformations, source checks, tests and private-input tooling |
| [tools/](tools/) | Optional reverse-engineering and GPU inspection tools |

Read [CLAUDE.md](CLAUDE.md) for the engineering contract, the [direct XEXRecomp README](xexrecomp_port/README.md) for the optional migration architecture and QA gate, and [Actions](https://github.com/AD010/Hulk-NativePC-Source/actions) for actual build results. The [shared checkpoint](native_port/docs/HULK_SHARED_INTEGRATION_CHECKPOINT.md) is dated evidence, not a live build status.

The direct XEXRecomp migration is not yet a playable release: its Windows compile-QA target does not certify first launch, gameplay, complete XDK 6534 synchronization/tiling semantics, authentic EoR rendering, original PC-style UI or stable FPS. The existing NativeXRenderer/EoR path remains the current best visual baseline and is retained as the default manual build until the direct runtime proves parity or improvement. Do not apply an incompatible European TU1 to the pinned USA executable.

**Start here:** [SECURE_BUILD_SETUP_RU.md](SECURE_BUILD_SETUP_RU.md). Keep source-only contributions free of copyrighted game assets and credentials.
