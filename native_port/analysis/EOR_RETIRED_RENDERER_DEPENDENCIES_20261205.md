# Independent EoR dependency audit after Release 347

Scope: original USA game, production HULK_EOR_ONLY Windows target; source
review and Release 347 logs, not a runtime certification.

## Verified wiring

- native_port/CMakeLists.txt: independent EoR uses standalone pinned
  DiligentCore and eor_win32_startup.cpp. Legacy NativeX target and
  native_x_renderer_hulk.cpp are only on the alternate branch.
  Release 347 actual Ninja graph reports NativeX compatibility targets
  absent. This does not establish removal of all Xenos/guest services.
- CMakeLists.txt retains rexglue_setup_target(incredible_hulk GPU_PLUGINS
  xenos) in normal Release. The optional static guest sync mode is a
  separate QA branch. Do not remove the plugin until the actual service
  contracts are replaced and validated.
- incredible_hulk_app.h sets exclusive EoR flags before the SDK creates
  presentation; main.cpp EorInitialize rejects any graphics provider,
  presenter or presentation ownership. eor_win32_startup.cpp creates
  sole native Vulkan host and registers native window.
- tools/gen_native_x_hooks.py HULK_EOR_ONLY wrapper captures original
  source call, executes __imp__sub once, then calls FinishOriginalPresent
  for Present. Legacy device callback does not own this route.
- eor_xdk_hook_bridge.cpp FinishOriginalPresent publishes original
  snapshots; ExclusiveEorSession claims and checks original timeline,
  normalizes epochs, validates target contract, prepares resources and
  calls native executor Submit. No fallback NativeX rendering.
- Release 347: bank verification passed original BuildingWithWindows
  ForwardLightmap4 and 200 VS / 3200 aspect cases. The actual game
  compilation failed in the geometry reuse optimization because the
  declared type is gpu::DecodedRuntimeGeometry (eor_diligent_aot_backend.h),
  not gpu::live::DecodedRuntimeGeometry. Both uses fixed in 57b47d3.

## SDK functionality retained and unresolved

Pinned ElGuslml/rexglue-sdk 4348a344eb86ae456e1ccf7d393085d720cc6ce6.
Inspect src/graphics/command_processor.cpp and graphics_system.cpp,
plus the game's ci/patch_sdk_native_only.py provider-free implementation.

- Base CP executes the ring, updates read pointer, dispatches interrupt,
  tracks swaps, performs EVENT_WRITE_SHD memory writes with endian
  conversion, WAIT_REG_MEM polling, coherent-register completion and
  vblank. These are not legacy rasterization. Removing them would break
  guest progress. WAIT_REG_MEM loops until comparison succeeds; no
  arbitrary timeout success may be introduced.
- Draw execution in ExecutePacketType3Draw is guarded by host_rendering().
  The provider-free subclass intentionally returns false for IssueDraw
  and IssueCopy; it owns no old rasterizer. Native Vulkan source replay
  is a different path. It is necessary to account for any original draw
  side effects not represented by the native XDK timeline.
- Pinned SDK EVENT_WRITE_ZPD can use SetOcclusionQueryResolver, otherwise
  follows its fake-sample-count policy. No corresponding resolver or
  memexport writeback was found in reviewed native app, startup, hook
  bridge, frame executor or command capture. This is an unresolved
  dependency risk, NOT proof that Hulk uses either in the failing path.
  Source mapping and pm4_candidates.csv contain WAIT_REG_MEM candidates;
  original string BuildOcclusion / OcclusionMap is not proof of GPU
  query use. Need original callsite/PM4 packet and shader evidence, then
  implement actual result ownership. Do not enable a fake sample count,
  invent writes, skip waits or restore the old renderer merely to pass.
- User log 029: provider-free CP and native Vulkan host initialized,
  first actual Present seq10, VM events separated by 40.889 s, later
  audio and original Draw rejection. The interval is NOT a measured
  duration of a particular VM function; multiple loading operations
  could be inside it. Existing producer/consumer profiling commits
  must be measured on a new binary before assigning the cause.
- Release 345 four resolutions: same Draw 384/489, pass13, rejected
  D3DCOLOR normal/tangent carrier. Complete original pair now passes
  private projection preflight. This does not validate live frame or
  prove other subsequent draws pass.
- Fences: OriginalEorGpuCompletion::Submit uses actual fence completion
  and an oldest-in-flight cap, fallback WaitForIdle if fence unavailable;
  destructor drains before teardown. Do not remove waits without a
  resource lifetime proof. Need profile evidence to isolate CPU capture,
  consumer validation/resources/preparation, driver submit and present.

## Run status

Release 348 one-shot owner request was blocked by the strict preflight
manual-only policy, before Windows compilation. It did not change game
sources or produce a ZIP. Release 349 explicit one-time path and scoped
policy validation (including five negative mutations) launched at source
cfc2f737108cf3b8e20a51a10c79f2d593324c61, Actions run 47532557419.
The original manual-only workflow and original source-policy test were
restored by hash after launch, no permanent push trigger, no second
workflow. At last check source preflight and native core Windows tests
passed; native Windows C++ regression stage in progress. This is not
a working game or a verified new ZIP. New decomp weight-update changes
after this source pin are not part of 349.
