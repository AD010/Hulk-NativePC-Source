# Decompilation status and continuation rules

**Snapshot:** 2026-12-21. This is a concise state summary; the full ledger and technical evidence remain in the linked resume files and private repository.

## External matching corpus — Project GAMMA (2026-12-29)

- The Project GAMMA v1.0.0 release publishes `hulk2008-x360-decomp-2026-12-28.zip`. Its GitHub release asset metadata reports SHA-256 `96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6`, matching the digest supplied for this task.
- The release describes 46,818 matched functions out of 53,200, approximately 49% by code size, 4,074 draft functions, and 630 known unresolved register-input cases. These are GAMMA's published figures, not NativePC completion metrics.
- GAMMA's public importer identifies three metadata tables: `functions.tsv`, `names/function_names.tsv`, and `missing_values.tsv`. The GAMMA `addresses.bin` map resolves guest PPC addresses to that GAMMA build's PC executable RVAs; those RVAs are not portable to this NativePC executable.
- **Kimi handoff metadata:** the supplied package contains `gamma-decomp-index.json` and `gamma-crosswalk.json`, but not the original GAMMA ZIP or the private mapped USA image. The metadata index SHA-256 was independently checked against the supplied `SHA256SUMS.txt`: `0b569e9d0c4fe5fbe04f6a0608cbc4c43f971a90ba940878175d03ceece1bc29`.
- Independent structural review of that derived index found 240,991 unique function records: 53,200 game-owned functions, 46,816 standalone matched plus 2 parent-emitted matched, 4,074 draft, 2,308 open without a draft, 24,506 library records and 163,285 jump stubs. The game-owned matched-byte ratio is 48.9673%; it is not NativePC completion. There are 698 missing-value rows in 630 functions. These figures are from Kimi's derived JSON, not a fresh parse of the original release ZIP.
- GAMMA's recorded source `default.xex` SHA-256 (`0d99a3df3d4947d2af0c85971e9ffe894fc4aa96d115c41c8b3226f139a8d5ad`) differs from NativePC's pinned USA XEX (`346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0`). Names, function boundaries and stub edges are leads only; they do not establish byte, ABI or semantic equivalence.
- The importer in `ci/import_gamma_decomp_archive.py` now distinguishes all six record categories, checks unique IDs/entries, positive non-overlapping 32-bit intervals, callsite addresses, source-member paths and referenced-member presence. It never extracts or reads GAMMA source bodies and deliberately excludes GAMMA executable RVAs. Synthetic regression fixtures pass in the new Linux source-contract job; the original release ZIP has not been parsed in this session because its bytes were not included in the handoff.
- `ci/crosswalk_gamma_decomp.py` compares current NativePC symbol/API/codegen address sets to GAMMA function intervals and reports exact, interior and absent addresses plus metadata-only stub chains. The relevant input files (`game.toml`, `xex_guest_runtime_api.h`, `missing_funcs.toml`, `indirect_funcs.toml`) are unchanged from Kimi's crosswalk base commit `9898b34e`; its supplied counts therefore still describe those address sets. The tool's own synthetic tests pass.
- `ci/verify_gamma_stub_targets.py` is the next evidence gate: it requires the owner-local mapped USA image with pinned SHA-256 `aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29` and PE image base `0x82000000`. It follows only unlinked immediate PPC `b/ba` instructions whose target equals the GAMMA claim; `bl/bla`, indirect branches and unverified chain hops fail closed. It does not edit either codegen TOML. The private image was not in the uploaded package, so no real-image verification has yet run.
- When the original release ZIP and the matching private mapped USA image are available, run the importer, then the crosswalk and verified-branch audit. Only after that should individual candidate mappings be reviewed against callers, full PPC ABI, data flow and existing NativePC evidence before implementation.

## Project GAMMA V1.0.2 SDK and December 28 decompilation — integration update 2026-12-30

The exact donor project is [GenryTheFox0/Project-Gamma](https://github.com/GenryTheFox0/Project-Gamma), release `v1.0.0` (published 2026-12-28). Its relevant release assets are:

- Developer Kit 1.0.2: `Project-GAMMA-V1-Developer-Kit-1.0.2.zip`, SHA-256 `b298ace55b0f3e9736af429632fd9a9b9eb57e2a9d328754f5b592a7bade6345`.
- X360 decompilation metadata: `hulk2008-x360-decomp-2026-12-28.zip`, SHA-256 `96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6`.
- V1 source snapshot: `Project-GAMMA-V1-Source.zip`, SHA-256 `49b369a90ee8dc79fad3205609b3b9033ab87a3c17a75d1ebc2cf995036286a9`.
- Separate Mod SDK package: `Project-GAMMA-v1.0.0-Mod-SDK-Windows-x64.zip`, SHA-256 `7c63cd35b095501e1614803b2e6d278aa181dcf4b8105178ebd92c1734ecfc17`.

The Developer Kit README says its build script downloads NativePC commit `d6c85d4a291321123245977afc91ab1a3cdcdcd8` and Xbox360XEXRecomp commit `f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e`, generates 128 C++ units and builds with Ninja. Those are historical pins used by GAMMA's V1.0.2 developer kit, not instructions to roll the current NativePC branch back. Current `main` has its own later XEXRecomp pin and CMake dependency graph. Do not import GAMMA's `addresses.bin` RVAs: they describe GAMMA's executable, not this NativePC build.

The current Windows Release workflow now:
1. Downloads the exact decompilation ZIP and checks its SHA-256 before parsing.
2. Runs the metadata importer, synthetic importer/crosswalk/branch-decoder tests, and crosswalks GAMMA's function intervals against current `game.toml`, runtime bridge constants, `missing_funcs.toml` and `indirect_funcs.toml`.
3. After authenticating the owner's USA XEX, restores its mapped PE image locally and verifies its exact mapped-image SHA-256.
4. Checks GAMMA jump-stub claims against the mapped USA image, accepting only instruction-decoded unlinked immediate PPC `b/ba` branches. It does not accept `bl/bla`, indirect veneers or unverified chain hops, and it never edits codegen TOMLs automatically.
5. Deletes the temporary mapped image after the audit. Neither the XEX, mapped image, GAMMA archive nor derived reports are published to the public repository.

The archive's recorded source XEX SHA-256 remains `0d99a3df3d4947d2af0c85971e9ffe894fc4aa96d115c41c8b3226f139a8d5ad`, different from the NativePC USA XEX `346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0`. GAMMA names, ranges and jump-stub claims therefore remain leads until the mapped-USA instruction audit and subsequent caller/ABI review. The workflow changes are committed but have not yet been executed on a Windows runner; no new real-archive or branch-audit result is claimed.

The Mod SDK's `gamma_symbols.py` uses GAMMA's `addresses.bin` to map PPC addresses to GAMMA PC RVAs. The mod/world/texture tools are not game-runtime dependencies. Keep their independent asset/modding ideas separate from the NativePC runtime and adapt only components whose data contracts and dependencies are proven.

## Canonical inputs and identity

- Target is the USA Xbox 360 executable, not a blind European XEXP transplant.
- Recorded USA XEX SHA-256: `346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0`.
- Verify the currently pinned private file and its manifest before using any mapped image or derived artifact.
- The public detailed resume is [native_port/analysis/DECOMP_RESUME.md](native_port/analysis/DECOMP_RESUME.md). It is large and has dated sections; inspect its newest pointer and compare against the current private `main`.

## Known completed/scoped evidence

- A historical exact-body ledger records 2015/2399 in its defined scope. It is not global coverage, not semantic completion and not a current percentage.
- A December 17 checkpoint records static PPC data-flow closure of 37 direct `EACollisionInfo` constructor callsites.
- December 21 private work includes a bounded PPC segment allocator harness, native-instruction comparison scenarios, and corrected provider acquisition/cursor semantics. See [private commit 9270e5d](https://github.com/AD010/hulk-cloud/commit/9270e5d6d3c68fd43e121c5d110d654a10620be1) and [latest private commit](https://github.com/AD010/hulk-cloud/commit/be93df685af717edc0dab01f682dfdfc64610436).
- Prior checkpoints include USA kernel virtual-memory import modeling, root-thread entry/cursor semantics, and extensive function/callsite matching. These are research results with explicit modeled API boundaries, not a live Xbox kernel or complete game runtime.

## What must not be claimed

- No overall decompilation completion percentage is established by the above counts.
- Static callsite closure is not proof of correct runtime behavior.
- A bounded Unicorn/native probe is not a complete PPC kernel implementation.
- Havok allocator/provider tests do not prove world, solver, TLS and game lifecycle integration.
- Do not describe the executable as fully decompiled or the game as playable based on these checkpoints.

## Next work

1. Read the latest `native_port/analysis/DECOMP_RESUME.md` and follow its private checkpoint pointer.
2. Inspect `hulk-cloud/main` dated folders and current commit history for a newer subsystem-specific resume than the December 4 VM checkpoint.
3. Continue at the first unresolved callsite/data-flow/API contract in the latest ledger. Reuse exact mapped-image identities and existing reproducers.
4. For each function, preserve PPC ABI, register/stack effects, memory writes, ordering, failure semantics and synchronization. Record USA address, callers, arguments, evidence, host implementation and integration test.
5. Never create placeholder bodies, guessed imports, fake success paths or instruction-level hooks in the final game path. See the mandatory owner contract in [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md).
