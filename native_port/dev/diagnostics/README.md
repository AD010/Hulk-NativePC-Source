# Developer diagnostics

Read-only diagnostic hook translation units live here rather than beside production EoR implementation. They are opt-in and are not part of the default production target:

- `native_gpu_hook_probe.cpp/.h` — per-site PPC ABI counters, compiled only with `HULK_NATIVE_GPU_HOOK_PROBE=ON`.
- `xdk_pm4_probe.cpp` — candidate PM4 builder observation, compiled only with `HULK_XDK_PM4_PROBE=ON`.
- `game_input_probe.cpp` — controller-polling callsite observation, compiled only with `HULK_GAME_INPUT_PROBE=ON`.

These probes do not implement input, modify guest state or redirect rendering. Keep their results separate from verified engine behavior.
