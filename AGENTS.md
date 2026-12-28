# Hulk engineering instructions

**First read [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md).** It is the cross-chat, cross-agent resume index for NativePC, original PC2008 Bridge, and decompilation. It records the current private checkpoint locators and evidence boundaries.

Read CLAUDE.md next: it is the canonical project contract for both workstreams.
For NativePC also read native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md.
Select the relevant skill under .agents/skills/; Claude Code and Work can read
the same SKILL.md explicitly. Do not assume a local tool is connected.

## Mandatory continuity retrieval

Before any new work, search the ChatGPT Library for the newest Hulk handoffs and
inspect current GitHub HEADs, recent diffs, private checkpoint pointers, and
Actions results. Read the matching workstream resume file. Do not say files or
context are unavailable until these sources have actually been searched.
A new conversation, context limit, or empty temporary workspace is never a
reason to repeat extraction, rebuild an existing research bank, or restart
completed reverse engineering. Restore only missing authenticated files from
the newest compatible private checkpoint, verifying hashes. If a particular
source is inaccessible, name that exact locator and permission boundary and
continue with all other available evidence.

Resume at the actual main HEAD and follow BRANCH_POLICY.md: main is the only writable branch for every chat and workstream. Never create or switch to feature/work/experiment branches, worktrees or PRs. Before every write, re-fetch main and use an expected-HEAD check; if another chat advanced it, rebase the patch logically onto the new main and retry without force. The executable guard is ci/require_main_branch.py. Preserve concurrent work.
Use the existing source tests and one manual Release workflow. Do not dispatch
a build without owner approval. Keep original game data and captures private.
Before publishing NativePC changes that affect code, tests, build configuration
or the workflow, run `python ci/run_hulk_source_preflight.py` from the latest `main`
checkout. It requires Python 3.13, Git, PowerShell 7 (`pwsh`) and `clang++` on
`PATH`. The runner extracts and executes exactly the existing `Validate NativePC
source and build entrypoint` PowerShell step from the `native_host` job; it also
runs the main-branch policy and source-gate regression tests. It does not download
private game assets or build/package the game application, although it compiles
and runs the focused C++ regression executables in that source step.
The current workflow has no `source_preflight` dispatch target. The manual
`native_host` target continues beyond the source gate into isolated Win32/
Vulkan host, package-GPU and CPU regression builds; it does not download an XEX
or create a game executable/ZIP. Record the tested revision, rerun after
concurrent source changes, and do not claim a green source gate without an
actual pass. If a session has only repository API access and cannot run the
gate, do not treat source inspection as test execution or dispatch an expensive
Release.
Never skip a failed test merely to get a green build.
Implement the next missing runtime link, not another status-only report.
Distinguish source tests, compiled Windows tests, and real gameplay evidence.

For PC2008 read pc2008_mod/docs/PC2008_RESUME.md before any file or source work.
For matching/decompilation read native_port/analysis/DECOMP_RESUME.md.
Restore only missing authenticated files from the latest private checkpoint;
update durable resume pointers and inventory at each material milestone.
