# Hulk engineering instructions

Read CLAUDE.md first: it is the canonical project contract for both workstreams.
For NativePC also read native_port/docs/NATIVE_PORT_REFERENCE_2026-11-25.md.
Select the relevant skill under .agents/skills/; Claude Code and Work can read
the same SKILL.md explicitly. Do not assume a local tool is connected.

Resume at actual main HEAD, inspect recent changes, and preserve concurrent work.
Use the existing source tests and one manual Release workflow. Do not dispatch
a build without owner approval. Keep original game data and captures private.
Implement the next missing runtime link, not another status-only report.
Distinguish source tests, compiled Windows tests, and real gameplay evidence.

For PC2008 read pc2008_mod/docs/PC2008_RESUME.md before any file or source work.
For matching/decompilation read native_port/analysis/DECOMP_RESUME.md.
Restore only missing authenticated files from the latest private checkpoint;
update durable resume pointers and inventory at each material milestone.
