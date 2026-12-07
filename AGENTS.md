# Hulk engineering instructions

Read CLAUDE.md first: it is the canonical project contract for both workstreams.
For NativePC also read native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md.
Select the relevant skill under .agents/skills/; Claude Code and Work can read
the same SKILL.md explicitly. Do not assume a local tool is connected.

Resume at actual main HEAD, inspect recent changes, and preserve concurrent work.
Use the existing source tests and one manual Release workflow. Do not dispatch
a build without owner approval. Keep original game data and captures private.
Before publishing NativePC changes that affect code, tests, build configuration
or the workflow, run `python ci/run_hulk_source_preflight.py` in the candidate
checkout (Python and PowerShell 7 required). The exact same checks run in the
manual `source_preflight` target of the existing workflow without private
downloads or compilation. Record the tested revision, rerun after concurrent
source changes, and do not claim a green source gate without an actual pass.
If a session has only repository API access and cannot run the gate, do not
treat source inspection as test execution or request an expensive Release.
Never skip a failed test merely to get a green build.
Implement the next missing runtime link, not another status-only report.
Distinguish source tests, compiled Windows tests, and real gameplay evidence.

For PC2008 read pc2008_mod/docs/PC2008_RESUME.md before any file or source work.
For matching/decompilation read native_port/analysis/DECOMP_RESUME.md.
Restore only missing authenticated files from the latest private checkpoint;
update durable resume pointers and inventory at each material milestone.
