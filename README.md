# Hulk — direct XEXRecomp Windows port (source-only workspace)

This public repository contains project source code and build scripts, not game data.

**The Incredible Hulk (2008)** is owned by its respective rights holders. No Xbox 360 `default.xex`, XEXP Title Update, ARC/IND files, game assets, decrypted PPC images, or generated guest-code output may be committed here.

The legacy ReXGlue/NativeXRenderer host work is based on the [TekRantGaming community project](https://github.com/TekRantGaming/incredible-hulk-recompiled) (MIT license). The primary migration target uses the separately pinned [TGP482 Xbox360XEXRecomp SDK](https://github.com/TGP482/Xbox360XEXRecomp). See `LICENSE`, `native_port/LICENSE` and `xexrecomp_port/LICENSE.upstream.txt`; preserve all upstream notices.

## Manual Windows Release

The **single** Windows GitHub Actions workflow is manual-only. Its default target is now the independent XEXRecomp Windows compile-QA path; the previous ReXGlue NativePC build is retained only as an explicitly named legacy rollback target. The original USA XEX stays in the private input repository, and compile-QA packages and raw logs are delivered only to the owner-private `hulk-cloud` release. Compile QA is not gameplay or release certification.

## Repository layout

| Directory | Purpose |
| --- | --- |
| [xexrecomp_port/](xexrecomp_port/) | Primary direct XEXRecomp migration: PPC/VMX128 codegen, XDK 6534 profile, independent Windows runtime and private compile-QA target |
| [native_port/](native_port/) | Legacy ReXGlue/NativeXRenderer path and shared EoR asset, renderer and reverse-engineering work; selected source modules are reused by XEXRecomp |
| [pc2008_mod/](pc2008_mod/) | Separate Win32 Direct3D 9 modification for the original PC release |
| [ci/](ci/) | Build-time transformations, source checks, tests and private-input tooling |
| [tools/](tools/) | Optional reverse-engineering and GPU inspection tools |

Read [CLAUDE.md](CLAUDE.md) for the engineering contract, the [direct XEXRecomp README](xexrecomp_port/README.md) for the primary migration architecture and QA gate, and [Actions](https://github.com/AD010/Hulk-NativePC-Source/actions) for actual build results. The [shared checkpoint](native_port/docs/HULK_SHARED_INTEGRATION_CHECKPOINT.md) is dated evidence, not a live build status.

The direct XEXRecomp migration is not yet a playable release: its Windows compile-QA target does not certify first launch, gameplay, complete XDK 6534 synchronization/tiling semantics, authentic EoR rendering, original PC-style UI or stable FPS. The legacy ReXGlue build is not the primary path. Do not apply an incompatible European TU1 to the pinned USA executable.

**Start here:** [SECURE_BUILD_SETUP_RU.md](SECURE_BUILD_SETUP_RU.md). Keep source-only contributions free of copyrighted game assets and credentials.
