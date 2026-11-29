# Free cloud Vulkan QA
The single manual Windows Release workflow defaults to an optional CPU Vulkan smoke test. The exact same EoR Win32 host is compiled into an EXCLUDE_FROM_ALL diagnostic target, not included in the release ZIP. The pinned Google Chrome for Testing distribution is used only for its Vulkan loader and SwiftShader ICD on the ephemeral runner. No browser is executed and no global Vulkan registry is changed.

The private release `AD010/hulk-cloud:hulk-ci-input-on-publish` may contain the owner-supplied full original USA game directory as `Hulk-USA-GameData.zip` (exactly one default.xex plus all original files, retaining relative directories). Missing input skips the gameplay stage; the independent host probe still runs. The source XEX alone and offline shader bank are not sufficient to run the game.

Diagnostic PNGs, logs and status.json are uploaded only to the private release, in a SHA/run-specific diagnostic ZIP. A successful synthetic clear/Present is not proof of game rendering, and captured screenshots require review. CPU Vulkan cannot establish hardware FPS, HDR, driver compatibility or complete gameplay. No additional workflow or GPU rental is created.
