# Free cloud Vulkan QA
The single manual Windows Release workflow defaults to an optional CPU Vulkan smoke test. The exact same EoR Win32 host is compiled into an EXCLUDE_FROM_ALL diagnostic target, not included in the release ZIP. The pinned Google Chrome for Testing distribution is used only for its Vulkan loader and SwiftShader ICD on the ephemeral runner. No browser is executed and no global Vulkan registry is changed.

The private release `AD010/hulk-cloud:hulk-ci-input-on-publish` may contain the owner-supplied full original USA game directory as `Hulk-USA-GameData.zip` (exactly one default.xex plus all original files, retaining relative directories). Missing input skips the gameplay stage; the independent host probe still runs. The source XEX alone and offline shader bank are not sufficient to run the game.

Diagnostic PNGs, logs and status.json are uploaded only to the private release, in a SHA/run-specific diagnostic ZIP. A successful synthetic clear/Present is not proof of game rendering, and captured screenshots require review. CPU Vulkan cannot establish hardware FPS, HDR, driver compatibility or complete gameplay. No additional workflow or GPU rental is created.

The existing owner-supplied Drive disc archive can also be read from a private, pinned source descriptor in hulk-cloud when the private ZIP is absent. No sharing permissions are changed, no Drive link is printed in public Actions logs, and no fresh upload is required from the owner. The archive length, USA XEX and original model/texture fingerprints must match before gameplay. The temporary disc is removed after extraction. Insufficient disk space, download quota, extraction failure or XEX mismatch remains an explicit blocked QA result. The official xdvdfs tool is used only to extract the original disc, never as a runtime dependency.

For explicit QA only, the process reads the real, complete resolved source color texture through a Vulkan staging copy. Up to 12 top-down 32-bit BMPs are saved only after the associated native Present call returns successfully. This does not prove monitor visibility or hardware performance; it supplies actual engine output even when desktop screenshots are unavailable. Normal game launches do not read back frames. Swapchain aliases are intentionally skipped.

Cloud QA runs the same compiled game twice, first at native 640x360 (original 16:9 aspect, no projection expansion), then native 640x400 (16:10, projection expansion). Both are small CPU-rendered QA viewports, not retail defaults or 720p upscale settings. Each case has its own logs, images and structured result; a successful first case alone does not certify the second. The pristine packaged TOML is copied and parsed before each launch; only the four test-local settings may differ. The original disc is extracted once per workflow.

## Private CPU/GPU failure correlation

The QA build writes at most twelve metadata-only `eor-rejected-*.json`
records per process in the existing private HULK_QA_CAPTURE_DIR. They include
the real original command index and Draw ordinal, attachment initialization
state at rejection, XDK fixed registers, target bindings, shader and sampler
identities, Clear and Resolve order. A large frame explicitly reports omitted
commands. No memory, shader code or texture/buffer contents are exported.

The existing GFXReconstruct 1.0.4 capture can also be converted using the
bundled gfxrecon-convert (bounded JSONL, no binary export). The private
analysis.json summarizes API calls, errors, logged frame rejections and the
per-frame CPU witnesses. A timed-out capture does not become successful
replay evidence. A Windows crash minidump, if present, is parsed in place
for exception and module-relative location only; the dump itself is not
uploaded. Symbolic call stacks still require matching private PDBs and
Microsoft CDB/WinDbg.

Offline analysis, including older private QA ZIPs, needs only Python:
```
python ci/analyze_hulk_cloud_dump.py PATH_TO_PRIVATE_QA.zip PATH_TO_PRIVATE_ANALYSIS.json
python ci/analyze_hulk_cloud_dump.py PATH_TO_PRIVATE_CRASH.dmp PATH_TO_PRIVATE_METADATA.json --minidump
```
A GPU trace without real Draw/Present calls cannot identify an original
CPU-side target rejection retroactively. Keep the original acceptance gate.
