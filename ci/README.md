# CI and NativePC validation map

This directory contains shared source-policy checks, regression tests,
format/resource tools, import/package audits and private-evidence utilities.
It is not a second game source tree.

## Active workflow

There is exactly one Windows Actions workflow:
`.github/workflows/hulk-free-windows.yml`.

It is manual-dispatch-only and exposes three independent targets:

- `native_host`: zero-Xbox Win64 validation. It runs the source gate,
  executable/archive policy regressions and focused C++ tests, builds the
  Win32/Vulkan host library and isolated NativePC package-GPU/resource
  libraries, then runs their CPU tests. It does not download or execute a
  USA XEX, produce `incredible_hulk.exe`, build a game ZIP, or publish a
  NativePC release.
- `pc2008_asi`: the separate original Windows x86/D3D9 ASI bridge. Its
  candidate files and optional private shader-bank check remain isolated from
  NativePC.
- `native_recomp_candidate`: an explicit interim gameplay-test candidate
  using direct pinned Xbox360XEXRecomp (not ReXGlue) with the existing
  NativePort EoR Vulkan host. It embeds/executes USA PPC code and Xbox
  compatibility services. Its QA ZIP is published only to private
  `AD010/hulk-cloud` and declares `zero_xbox_compatible=false` and
  `gameplay_certified=false`. It is not the final independent Win64 port.

There are no push/PR build triggers and no second workflow. The XEXRecomp
candidate remains opt-in and does not change the `native_host` zero-Xbox
build or its fail-closed executable gate.

## NativePC source gate

`run_hulk_source_preflight.py` extracts and runs the exact
`Validate NativePC source and build entrypoint` PowerShell step from the
`native_host` job. It first enforces the single-main branch policy and runs
its launcher regressions. The extracted step runs zero-Xbox/source contracts,
checks the executable/archive policy, then configures `HULK_NATIVE_CORE_ONLY`
and builds/runs a focused set of native C++ regressions. It does not fetch
private game data, build the full Vulkan host graph, create a game executable,
or package a game.

Run it from a checkout of the current `main` with Python 3.13, Git,
PowerShell 7 (`pwsh`), Visual Studio C++ tools, CMake, Ninja and clang-cl
available on `PATH`:

```powershell
python ci/run_hulk_source_preflight.py
```

A source inspection is not a test pass. Record the exact revision and the
actual command result; never weaken or skip a failing test to obtain a green
gate.

## Directory contents

- `test_*.py` and `*_test.cpp`: source/ABI/format/runtime regressions and
  synthetic fixtures. `test_hulk_nativepc_source_contracts.py` protects the
  current PC-GPU graph, the original USA IND/ARC runtime, the single shared
  Diligent mesh-buffer backend and source-provider boundaries. The backend
  CMake graph regression verifies one compilation source and all consumers;
  tests do not contain proprietary game bytes.
- `eor_export_*.cpp`, `eor_verify_native_pc_packages.cpp`: offline converter
  and package-verifier tools. Their successful compilation is not evidence
  that private game archives were exported during CI.
- `run_hulk_source_preflight.py`, `require_main_branch.py`: exact source-gate
  launcher and branch guard.
- `audit_*.py`, `verify_*.py`, `stage_*.py`, `private_*.py`: independent
  audits and owner-controlled private staging utilities. They are not
  additional product build systems.
- `import_gamma_decomp_archive.py` and its synthetic tests read the SHA-pinned Project GAMMA function/name/register-warning tables only; GAMMA executable RVAs and source payloads are excluded.
- Historical PPC/XEX/ReXGlue patchers and decompilation helpers remain only
  where needed by source research or private evidence. They are not wired
  into the current NativePC workflow.

The original PC2008 project remains under `pc2008_mod/`; its x86/D3D9
deliverables must never be merged into the NativePC x64 runtime.
