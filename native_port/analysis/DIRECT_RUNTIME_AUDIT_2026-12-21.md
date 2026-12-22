# Direct NativePC runtime audit — 2026-12-21

## Revision and evidence boundary

- Public source: `AD010/Hulk-NativePC-Source`, branch `main`, audited HEAD `098dafe46c13d02601ebd3e2de6ff0bfa0b050e5`.
- Private research pointer: `AD010/hulk-cloud/main` at `be93df685af717edc0dab01f682dfdfc64610436` when inspected.
- Windows Build #970: [Actions run 50777161373](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/50777161373), built from `1113e2a49c8df9c94c24f71e43f4721c836601b6`.
- Comparing #970's source revision with this HEAD reports 8 later commit(s); the intervening changes are documentation-only, with no C++/CMake/workflow source changes.
- #970's workflow does not create the `incredible_hulk.exe` process. It compiles, runs its source/regression checks, verifies the package/PE/runtime inputs and publishes the ZIP, but it does not prove that the packaged game starts.
- No current-revision game launch log or current-revision gameplay capture was found in the inspected public/private checkpoints. Historical December 9 sync-only logs and the older 33-frame QA sample are not current-build gameplay acceptance.

This is a source-level integration audit. It is not a Windows build, a source-preflight pass, a launch test, a visual QA pass or a gameplay certification.

## Confirmed in the direct XEXRecomp build path

The active builder is `ci/build_hulk_nativepc_direct.ps1`, whose CMake source is `native_port/recompiler`. The legacy `native_port/BUILD_WINDOWS.ps1` / NativeX hook-generator path must not be used to infer what the current direct executable contains. The direct target includes `src/game/*.cpp` through the pinned XEXRecomp `add_xex_image()` CMake function, so `native_port/recompiler/src/game/tu1_hooks.cpp` is part of the direct guest build.

The direct `GameInfo` registers `OnNativeWindow`, `OnNativeMessage`, and `native_input::ApplyPad`; `.ui` is deliberately null. `OnNativeWindow` initializes the native input bridge and installs the standalone EoR Vulkan host before guest boot. The Win32/Vulkan path has a real composite/output callback and calls the swapchain Present; successful submission is propagated as `NativeFrameSubmission::Submitted`. This establishes that a Present implementation is connected in source. It does **not** establish that the current game executable reached a valid game Draw or displayed a correct frame.

## Unfinished runtime integrations found in the direct path

### Render-target content history

`native_port/src/eor_diligent_scene_targets.h` defines `OriginalTargetContentHistory`, `CapturePresentedOriginalTargetContent()`, and compatibility checks for device, logical/physical size, graph topology, target extents, formats and sample counts. `ci/eor_original_target_graph_test.cpp` covers synthetic capture, inheritance and resize rejection.

`native_port/src/eor_xdk_hook_bridge.cpp`'s `OriginalTargetContract()` already accepts `previous_content`, but its live owners do not supply it:

- `AutomaticEorOwner::Accepts()` calls the contract with no prior history.
- Live FIFO finalization calls it with no prior history.
- The ordinary frame Drain path calls it with no prior history.
- The worker owner-catalog construction path also calls it with no prior history.

The bridge contains no runtime call to `CapturePresentedOriginalTargetContent()`. After a successful `Submitted`/Present, the owner must capture and retain the content state for the *same live GPU target generation*; failed Present, device/swapchain replacement, graph/storage change or resize must not publish or reuse stale history. The existing planner contract and regression are already present; the missing part is owner-scoped runtime lifecycle wiring.

### Havok

The December 21 root-memory/fixed-provider work has a 10,030-case differential comparison against the SHA-verified USA PPC image. The continuity index explicitly says the native world, solver and root-thread TLS are still unverified and are not installed as the game's physics runtime. The direct `game.toml` and `tu1_hooks.cpp` do not install a source-verified USA Havok step/catch-up callback. An allocator test is not a running Havok world or gameplay physics proof.

### Audio

The direct CMake path forces `HULK_ENABLE_XMA_COMPAT_DECODER=ON` and `HULK_BUILD_XBOX_AUDIO_COMPAT=ON`, and compiles `eor_xdk_fmod_bridge.cpp`. This is a correction to any conclusion based on the legacy CMake file.

However, the FMOD update service starts disabled (`g_native_fmod_enabled=false`). `StartNativeFmodUpdateService()` and `ConfigureNativeFmodSource()` are required to activate/bind this native FEV/FSB3 path. The call site found for them is in the legacy `native_port/src/incredible_hulk_app.h` setup, not the direct XEXRecomp host/guest path. No direct FMOD update override/start call was found in `game_info.cpp`, `hulk_native_eor_host.cpp`, `eor_xdk_hook_bridge.cpp` or `tu1_hooks.cpp`. This means the dedicated native FMOD adapter is not proven active in the direct executable; it does not prove that every original guest/SDK audio route is silent.

### Input and PC settings

The direct input bridge is active: Win32 Raw Input collects relative mouse deltas, keyboard state is mapped into the guest XInput ABI through `GameInfo::pad`, and the input bridge publishes PC prompts. Focus loss and shutdown release clipping/cursor state and unregister Raw Input.

The mouse currently emulates the guest right stick. `hulk_native_input.cpp` fixes sensitivity at `4.0f` and explicitly says the USA direct-camera memory layout is not certified. `native_input_map.cpp` also labels this as analog emulation, not a direct camera hook. Therefore native mouse-to-camera integration and user-configurable sensitivity remain incomplete.

The PC Settings helpers and `ci/eor_original_pc_menu_input_test.cpp` exist, but the test is synthetic. In the current bridge, `TickOriginalFrontendExit()` has a definition but no call site; its PC Settings key/escape handlers therefore are not connected to the active direct guest frame/input path. `GameInfo::ui` is null, so the custom PC Settings helpers must not be reported as an active in-game menu.

### Saves

The direct recompiler CMake applies the USA SDK save-slot patch that redirects the original save payload through the Windows Documents save root. This is implementation evidence only. No current-revision in-game save → exit → relaunch → load validation was found; payload compatibility remains tied to the original USA save format.

## Next implementation order

1. Wire target-content history into the per-`AutomaticEorOwner` lifecycle. Capture only after successful real Present; pass only compatible history to the next contract; invalidate on owner/device/swapchain/resource-generation/size changes. Extend the existing graph tests for failed submission, owner replacement, resolution changes and the ordinary/Live paths.
2. Add a source-verified direct XEXRecomp integration for the native audio service, or prove the original guest audio path is complete. Do not transplant NativeX hook addresses into the direct XEXRecomp ABI without proving the call sites and calling convention.
3. Continue Havok reverse engineering from the USA instruction evidence: thread/TLS context, world construction, collision agents, solver, step/catch-up, and host threading. Preserve the validated allocator work; do not equate it with physics completion or raise FPS before simulation invariants are demonstrated.
4. Connect PC Settings to a real, source-verified direct input/menu callback; expose sensitivity and bindings from the persisted NativePC settings. Replace right-stick mouse emulation only after the USA camera ABI is proven.
5. Run actual in-game save/reload, audio playback/update, menu and camera tests once a runnable build is available.
6. Add a fail-closed process-start/launch check to the existing manual workflow only after choosing a runner-safe test contract. A CI window/device probe must not be described as the user's NVIDIA Vulkan gameplay test.
7. Validate on the target Windows/NVIDIA system: launch, first guest Draw, first successful Vulkan Present, several minutes of gameplay, pause/menu, movement/camera, physics at variable frame rate, audio, save/reload, Alt+Tab/focus, 2560x1600 output, then audit the ZIP for Xbox/XDK/runtime dependencies.

## Local execution boundary for this audit

The available authoring runtime had Python 3.13 rather than the required Python 3.12 and no `pwsh`. Git and `clang++` were present, but a local checkout/network fetch was unavailable and the DevKit connection reported no paired device. Therefore this session did not run `ci/run_hulk_source_preflight.py`, compile the direct target, start the Windows EXE or test on the RTX 5070 Ti. No source/build/workflow change and no ZIP were produced.

## Audited source entry points

- [Direct builder](https://github.com/AD010/Hulk-NativePC-Source/blob/main/ci/build_hulk_nativepc_direct.ps1)
- [Direct XEXRecomp CMake](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/recompiler/CMakeLists.txt)
- [Direct game callbacks](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/recompiler/src/common/game_info.cpp)
- [Direct guest hooks](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/recompiler/src/game/tu1_hooks.cpp)
- [Win32 input bridge](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/recompiler/src/common/hulk_native_input.cpp)
- [Mouse/XInput mapping](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/src/launcher/native_input_map.cpp)
- [EoR source/Present bridge](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/src/eor_xdk_hook_bridge.cpp)
- [Target-history planner](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/src/eor_diligent_scene_targets.h)
- [Target-history regression](https://github.com/AD010/Hulk-NativePC-Source/blob/main/ci/eor_original_target_graph_test.cpp)
- [FMOD adapter](https://github.com/AD010/Hulk-NativePC-Source/blob/main/native_port/src/eor_xdk_fmod_bridge.cpp)
- [PC menu regression](https://github.com/AD010/Hulk-NativePC-Source/blob/main/ci/eor_original_pc_menu_input_test.cpp)
- [Havok continuity index](https://github.com/AD010/Hulk-NativePC-Source/blob/main/HULK_CONTINUITY_INDEX.md)


## Superseding manual-start evidence — 2026-12-21

A later user-supplied `hulk.log` is now available and is analysed in [BUILD_LOG_2026-12-21.md](BUILD_LOG_2026-12-21.md). It proves manual startup reached USA guest thread creation and opened the USA ARC resource set; it does not record a first authentic EoR Draw/Present, an exception or a process exit code. It also reports 38 unresolved import ordinals.

The previous private import-callsite research was located and reused: CP271/CP272/CP273/CP282 in `AD010/hulk-cloud`. In particular, eight of the logged missing XAM imports have 11 direct PPC relative-`BL` callsites in CP271/CP272. This does not establish that those calls executed during the supplied run. The four unresolved kernel imports are not in the CP271 direct-`BL` list, but indirect references remain outside that scan's scope. Do not infer a crash cause or add no-op imports from this log alone.


## Superseding source verification — direct FMOD hook is integrated

A full repository-tree inspection found `native_port/recompiler/src/game/fmod_hooks.cpp`, which the earlier audit's targeted file list omitted. The statement in the original Audio subsection and the former implementation-order item 2 saying that the direct runtime lacks its FMOD update hook is withdrawn.

Verified current source path:

- `native_port/recompiler/src/common/hulk_native_eor_host.cpp` calls `StartNativeFmodUpdateService()` and `ConfigureNativeFmodSource(*assets)` after installing the authenticated USA asset root, and calls `StopNativeFmodUpdateService()` during shutdown.
- `native_port/recompiler/src/game/fmod_hooks.cpp` implements a literal `PPC_FUNC(sub_82841DB0)`: it captures the original EventSystem owner from guest `r3`, calls `__imp__sub_82841DB0(ctx, base)` once, and finishes the native update using the original result. The pinned `add_xex_image()` source collection includes the `src/game/*.cpp` files.
- `ci/test_hulk_xex_eor_bridge_source_ownership.py` verifies the FMOD API, pinned update-body verification, the capture → original call → finish order and host start/configure/stop sites. The existing Windows workflow runs this check at its NativePC validation stage.

This establishes source integration and a source-test gate for the FMOD update adapter. It does **not** establish successful Windows compilation of this revision, live native audio output, complete replacement of the guest XMA/XDK audio path, or gameplay playback. The direct CMake target still builds the XMA/Xbox audio compatibility adapter; full Xbox-free audio is therefore still unfinished.

No C++ source change is made by this correction. It supersedes only the stale audio conclusion above and the stale next-step item that asked to add a direct FMOD update hook. The remaining independent blockers and the no-gameplay-evidence qualification are unchanged.
