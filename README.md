

- Public `main` was verified at `93d2b9cbc04a7b80ba11fa3611c44983947170ea` after integrating the XMA2 packet-reader and GAMMA shader-identity research branches.
- Windows Actions [#1338](https://github.com/AD010/Hulk-NativePC-Source/actions/runs/52177002411) passed on that exact revision. The result covers the configured Vulkan host, normalized HPK/DDS PC GPU/resource path and native CPU tests. It creates no game executable, ZIP or release candidate and does not demonstrate a real game frame or gameplay.
- The research merge adds 11 source-only files. The XMA2 reader and GAMMA tools are not production runtime integrations.
- The native PC-GPU asset path is still HPK-based; the original IND/ARC catalog from the historical preservation branch is not safely integrated. See [current branch disposition and blockers](BUILD_STATUS.md#branch-disposition).
- Branch refs remain on GitHub, including three refs used by open PRs #4, #5 and #6. No refs were deleted because the available GitHub connection has no branch-delete operation.
- `pc2008_mod/` was not changed. The local source preflight was not run in this session.

### Earlier direct-runtime evidence — 2026-12-21