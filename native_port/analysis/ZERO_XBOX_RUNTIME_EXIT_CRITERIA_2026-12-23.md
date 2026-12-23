# Zero-Xbox runtime audit and exit criteria — 2026-12-23

This audit defines the actual completion boundary requested for the NativePC project: a standalone Windows x64 game with no Xbox executable, guest CPU, Xbox memory model, XDK/XAM/kernel service, Xenos device path, Xbox archive provider, or required Xbox DATA/ARC/IND at runtime.

It is an evidence ledger, not a claim that the port is complete. No overall decompilation percentage is inferred.

## 1. Current shipped candidate: exact source-level blockers

### Executable and guest runtime

- `native_port/recompiler/CMakeLists.txt` fetches `TGP482/Xbox360XEXRecomp` at pinned revision `f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e`.
- The direct target still generates and dispatches the USA PPC title. It includes the XEX guest runtime, guest virtual-memory layout, guest threads, import resolution and XDK/XAM/kernel service implementations.
- `native_port/recompiler/src/common/hulk_builtin_guest_image.cpp` loads PE resource `HULK_PC_GUEST_IMAGE/101`. The Windows EXE therefore contains the original USA guest image even though the runtime ZIP has no loose `default.xex`.
- `native_port/recompiler/tools/package_runtime.py` explicitly refuses to package an EXE without this resource. Its manifest marks the candidate as `single_executable_static_xexrecomp_eor_vulkan_candidate_no_bundled_xbox_data` and `gameplay_certified: false`.
- The candidate still uses `xex_guest_runtime_api.h`, `hulk_eor_guest_bridge.*`, `eor_xdk_hook_bridge` and Xbox-specific SDK patching in the build.

**Consequence:** a single Windows EXE and absence of loose XEX/XBE files are packaging properties only. They do not remove Xbox code or the guest execution model.

### Required runtime game data

- `native_port/recompiler/src/common/hulk_native_eor_host.cpp` includes `eor_native_archive_source.h` and resolves an original USA data root.
- The active startup selector validates the USA `INDEX.IND` and then requires the matching original `MODELS.ARC`/`TEXTURES.ARC` family through `FindGraphicsArchives`.
- Startup registers that original root with `InstallOriginalEorGameAssetRoot`; the native EoR capture/renderer path continues to obtain original resource records from those archives.
- `package_runtime.py` omits `DATA/ARC/IND` from the ZIP and explicitly states that the user must have a separately installed USA game-data root. The package therefore still depends on Xbox-format game data at runtime, just not bundled inside the ZIP.

**Consequence:** “no Xbox data bundled” is not equivalent to “no Xbox data required.”

## 2. Native asset conversion already available — not yet a replacement path

### Texture package

Private checkpoint CP303 records a verified host package:

- `textures.hpk`: 6,669 / 6,669 indexed USA texture records.
- 43,471 parsed subresources.
- SHA-256: `5ab8773dde6477bdf96df258a6e3abeb68de16004212a30b6aa566245c3dac70`.

### Model package

Private checkpoint CP304 records:

- `models.hpk`: 3,806 indexed geometry records out of 4,174 USA Models entries.
- 17,140 indexed meshes, 2,522,989 vertices and 5,815,287 triangle indices.
- SHA-256: `c5350926249cee046bf2d5a1b4bd5814145f8be59818a65062b4f2c723398e91`.
- The remaining 368 records were valid source records but had no indexed geometry. They are explicitly classified; they are not decoded into a native non-render-geometry resource format.

### Integration status

- `native_port/src/eor_native_pc_game_data.*` defines a host-only `NativePcGameDataCatalog` that reads `models.hpk` and `textures.hpk`, creates a `NativeWorldStream`, and uploads native DDS textures.
- The verified production startup path in `native_port/recompiler/src/common/hulk_native_eor_host.cpp` does not construct this catalog. It instead selects and installs the original USA archive root.
- `package_runtime.py` allowlists the EXE, its Windows DLL dependencies, configuration/license/readme and the small authenticated `eor_offline` source-bank set. It does not add `models.hpk` or `textures.hpk`.
- CP303/CP304 explicitly do not prove live model/material/texture Draw integration.

**Consequence:** the native packages are genuine conversion outputs, but they do not yet replace the archive-backed production asset path. The 368 non-indexed resources and other non-model/texture data classes remain to be handled.

## 3. Game subsystems that still need native Win64 implementations

| Subsystem | Evidence-backed state | Zero-Xbox exit condition |
|---|---|---|
| CPU/game logic | Main game still executes as PPC guest code via XEXRecomp | Recover and port all reachable gameplay/runtime logic to source-level Win64; no PPC dispatcher or guest image remains |
| Platform services | XDK/XAM/kernel import layer and guest ABI remain | Replace every reachable API with a Windows-native service and remove XDK/XAM/kernel compatibility |
| Memory/threads | Some Win64 allocators, provider and `NativeHavokThreadMemory` cache owner exist | Replace guest memory/address-space/thread semantics; connect source-verified native owners to real game lifecycle |
| Graphics | Win32/Vulkan host and substantial Diligent renderer exist; guest draw/texture/material state still feeds it | Native game render graph and resource ownership with no guest draw interception, Xenos register/memory model or original archive provider |
| Assets | Complete texture HPK and partial renderable model HPK exist | Convert every required model/non-model/effect/animation/collision/UI resource to documented host formats; integrate them in production startup and Draw |
| Physics | Native Havok heap, provider, scheduler and per-thread cache work exist; no complete gameplay world/solver acceptance | Implement world construction, collision agents, islands, constraints, contacts, solver, integration and correct job dispatch/TLS; validate variable frame rate |
| Animation/gameplay | Some native animation and source-matched helpers exist | Full update/event/root-motion/skinning/character and gameplay object path must run without guest functions |
| Audio | FMOD update adapter and native Windows audio adapters exist; XMA/XDK guest path remains | Native event/project/bank path with no XMA/XDK service or guest audio calls |
| UI/input | Native keyboard/Raw Input and settings helpers exist; active game menu/camera path is not fully integrated | Actual PC menu/settings/prompts, mouse camera and input mapping used by the native game loop |
| Saves | Windows Documents path/format code exists | Verified new save, exit, relaunch, load and compatibility cycle using only native Windows storage |
| Packaging | No loose XEX/XBE; PE/ZIP and DLL checks pass | No embedded guest resource, no Xbox executable/runtime/data requirement, no XDK/XAM/kernel/Xenos dependencies, and all converted data included |

The rows are independent acceptance gates; a helper, synthetic unit test, archive conversion or static source hook does not pass the full subsystem.

## 4. Release must fail until every zero-Xbox condition is true

A final package may only be labelled fully native when all are verified against the exact installed build:

1. No `HULK_PC_GUEST_IMAGE` PE resource and no original XEX/XBE or other guest image anywhere in the installed product.
2. No XEXRecomp SDK, PPC code generation/dispatch, guest address space, guest threads, guest import resolver, XDK/XAM/kernel service or XEX guest bridge in the build graph or runtime.
3. No Xenos/EDRAM/PM4/ReXGlue/NativeX path, compatibility device shim or Xbox-style controller path in the active runtime.
4. No runtime lookup of `INDEX.IND`, `MODELS.ARC`, `TEXTURES.ARC`, `TEXSTREA.ARC` or any other Xbox DATA/ARC bank. The runtime opens only the converted NativePC packages.
5. Every asset required by the complete game is represented in the native package set and consumed by the live game; no hidden fallback to original Xbox archives.
6. Full gameplay acceptance: launch, first frame/Present, authentic scenes, movement/camera, combat/destruction, missions, animation, physics under variable frame rate, PC menu/input, audio, save/reload, focus/Alt+Tab, 2560x1600 display, and sustained stability.
7. PE import audit and package inventory are fail-closed; the exact ZIP and EXE are hashed after assembly and validated on the target Windows/NVIDIA system.

## 5. Latest build evidence

Build #982, run [51438610654](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/51438610654), successfully compiles and packages source revision `c0d261eb0fd8d88ef45050a68ee53cf02a779f25`. The ZIP was downloaded back from the private release and byte-for-byte matched its build output (SHA-256 `62c7ed6188ed52c6ed2a43ceb8591c01c8b8d10caf4ee0a8977f71921b4c6ccf`).

That workflow does not launch `incredible_hulk.exe`. It proves compile/package and package provenance only. It does not pass any of the zero-Xbox exit criteria above.

## 6. Source locations

- [Direct runtime CMake](../recompiler/CMakeLists.txt)
- [Embedded USA guest image loader](../recompiler/src/common/hulk_builtin_guest_image.cpp)
- [Production host startup and original asset-root selection](../recompiler/src/common/hulk_native_eor_host.cpp)
- [Native host asset catalog](../src/eor_native_pc_game_data.cpp)
- [Runtime package builder and manifest gate](../recompiler/tools/package_runtime.py)
- Private CP303: complete texture package export
- Private CP304: model geometry package export and 368-record disposition
- Private CP320/321: bounded Havok cache owner and SDK 5.1 dispatcher cross-check

This document intentionally does not assign an overall completion percentage: the active runtime remains guest-based and multiple major systems have no end-to-end native gameplay validation.
