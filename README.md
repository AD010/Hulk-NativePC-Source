# Hulk NativePC — source-only public build workspace

This public repository contains project source code and build scripts, not game data.

**The Incredible Hulk (2008)** is owned by its respective rights holders. No Xbox 360 `default.xex`, XEXP Title Update, ARC/IND files, game assets, decrypted PPC images, or generated guest-code output may be committed here.

The host-side launcher and integration work is based on the [TekRantGaming community project](https://github.com/TekRantGaming/incredible-hulk-recompiled) (MIT license). See `LICENSE` and `native_port/LICENSE`. ReXGlue and NativeXRenderer are fetched at build time; preserve their notices.

## Manual Windows Release

The **single** Windows GitHub Actions workflow is manual-only: a source edit
cannot start a build. Its owner must configure private input access and
explicitly dispatch a Release. The original USA XEX stays in a separate
private repository, and any validated ZIP is delivered privately, never
attached as a public Actions artifact.

## Repository layout

| Directory | Purpose |
| --- | --- |
| [native_port/](native_port/) | Windows x64 recompilation of the original Xbox 360 USA game; independent EoR Vulkan is the target |
| [pc2008_mod/](pc2008_mod/) | Separate Win32 Direct3D 9 modification for the original PC release |
| [ci/](ci/) | Build-time transformations, source checks, tests and private-input tooling |
| [tools/](tools/) | Optional reverse-engineering and GPU inspection tools |

Read [CLAUDE.md](CLAUDE.md) for the engineering contract, the [NativePC README](native_port/README.md) for build and architecture details, and [Actions](https://github.com/AD010/Hulk-NativePC-Source/actions) for the latest actual build result. The [shared checkpoint](native_port/docs/HULK_SHARED_INTEGRATION_CHECKPOINT.md) is dated evidence, not a live build status.

The NativePC project is experimental. Compilation and ZIP verification do not establish authentic independent EoR gameplay, original menu rendering or stable FPS. Do not install an incompatible European TU1 alongside the pinned USA executable.

**Start here:** [SECURE_BUILD_SETUP_RU.md](SECURE_BUILD_SETUP_RU.md). Keep source-only contributions free of copyrighted game assets and credentials.
