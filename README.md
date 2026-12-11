# Hulk — NativePC and direct XEXRecomp development (source-only workspace)

This public repository contains project source code and build scripts, not game data.

**The Incredible Hulk (2008)** is owned by its respective rights holders. No Xbox 360 `default.xex`, XEXP Title Update, ARC/IND files, game assets, decrypted PPC images, or generated guest-code output may be committed here.

The legacy ReXGlue/NativeXRenderer host work is based on the [TekRantGaming community project](https://github.com/TekRantGaming/incredible-hulk-recompiled) (MIT license). The primary migration target uses the separately pinned [TGP482 Xbox360XEXRecomp SDK](https://github.com/TGP482/Xbox360XEXRecomp). See `LICENSE`, `native_port/LICENSE` and `xexrecomp_port/LICENSE.upstream.txt`; preserve all upstream notices.

## Manual Windows Build

The **single** Windows GitHub Actions workflow has one game target: `xbox_nativepc`, built from the direct XEXRecomp runtime and pinned USA XDK 6534 profile. The game build does not select or link ReXGlue/NativeXRenderer. The former NativeX/EoR renderer source remains in the repository for reverse-engineering reference and shared source evidence, not as a selectable game build. The separate `pc2008_asi` target is the unrelated original-PC bridge.

The Windows job privately authenticates the original USA XEX, runs PPC code generation, builds the Windows host and generated game-code DLL, and stores its candidate package only in the owner-private `hulk-cloud` release. A compiled candidate is not by itself proof of complete gameplay, original EoR render parity, menu/input parity or release certification.

## Repository layout

| Directory | Purpose |
| --- | --- |
| [xexrecomp_port/](xexrecomp_port/) | Primary direct XEXRecomp game path: PPC/VMX128 codegen, USA XDK 6534 HLE, Windows host and private runtime candidate; remaining runtime/visual/gameplay gates are documented |
| [native_port/](native_port/) | Retained NativeXRenderer/EoR source and reverse-engineering evidence; not a selectable or compiled game target in the primary Windows workflow |
| [pc2008_mod/](pc2008_mod/) | Separate Win32 Direct3D 9 modification for the original PC release |
| [ci/](ci/) | Build-time transformations, source checks, tests and private-input tooling |
| [tools/](tools/) | Optional reverse-engineering and GPU inspection tools |

Read [CLAUDE.md](CLAUDE.md) for the engineering contract, the [direct XEXRecomp README](xexrecomp_port/README.md) for the primary runtime architecture and its remaining release gates, and [Actions](https://github.com/AD010/Hulk-NativePC-Source/actions) for actual build results. The [shared checkpoint](native_port/docs/HULK_SHARED_INTEGRATION_CHECKPOINT.md) is dated evidence, not a live build status.

The direct XEXRecomp runtime is now the only game build selected by the Windows workflow, but it is not yet a certified playable release. The current candidate build is blocked from certified release mode while 6534 synchronization/tiling/query semantics and game regressions remain incomplete; authentic EoR rendering, original PC-style UI/input, full gameplay, saves/audio and stable performance still require validation. The NativeXRenderer/EoR implementation is retained as source reference only, not as a fallback build choice. Do not apply an incompatible European TU1 to the pinned USA executable.

**Start here:** [SECURE_BUILD_SETUP_RU.md](SECURE_BUILD_SETUP_RU.md). Keep source-only contributions free of copyrighted game assets and credentials.
