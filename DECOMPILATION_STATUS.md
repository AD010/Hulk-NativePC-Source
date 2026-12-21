# Decompilation status and continuation rules

**Snapshot:** 2026-12-21. This is a concise state summary; the full ledger and technical evidence remain in the linked resume files and private repository.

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
