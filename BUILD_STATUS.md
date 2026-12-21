# Build and packaging status

**Snapshot:** 2026-12-21

## Latest observed public Windows build

- Workflow run: [50777161373 — Build #970](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/50777161373).
- Result: completed successfully.
- Job: `Hulk NativePC - existing EoR Vulkan application`.
- The run validated source and entrypoints, authenticated private USA EoR/PC UI banks and the USA XEX, restored incremental private caches, built the direct XEXRecomp guest with the existing EoR Vulkan host into one NativePC executable, checked the source-free runtime ZIP and provenance, and delivered the ZIP to an owner-private release.
- The artifact listing endpoint returned no downloadable Actions artifact. The private release delivery step completed, but this document intentionally does not invent an asset URL.
- The exact workflow head SHA must be read from the run before treating this as verification of a particular source revision.

## What the successful run proves

It proves that the configured Windows build/package job completed for the run's exact source revision and authenticated private inputs. It does not prove a successful game playthrough, full EoR frame, correct pixels, visual parity, physics, audio, saves, native input, HDR, or complete runtime independence.

## Required build discipline

- Existing manual Release workflow only. No additional workflow or automatic expensive build.
- Do not dispatch Release/package jobs without owner approval.
- Before source edits, read [AGENTS.md](AGENTS.md) and run the documented source preflight from a current checkout when the environment supports it.
- Record exact HEAD, workflow run, job, result, skipped jobs, artifact name/hash if actually returned, and the distinction between compilation and gameplay.
- A skipped job is not a pass. A source-only test is not a Windows build. A Windows build is not GPU or gameplay validation.
- Do not claim a current build from an older successful run. Confirm its head SHA and compare it with current `main`.
