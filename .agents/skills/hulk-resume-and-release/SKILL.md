---
name: hulk-resume-and-release
description: Resume parallel Hulk development safely, implement missing runtime paths and enforce source, compile, gameplay and Release acceptance.
---
Read CLAUDE.md and AGENTS.md. Start at actual main HEAD, inspect recent commits
and changed files, then select the smallest complete missing runtime behavior.
Re-use existing assets, tests and patch plan. Avoid overlapping edits and
publish only fast-forward commits against the inspected parent; on conflict
re-read the new HEAD. Record exact evidence and remaining blockers, not guessed
percentages. Run targeted regressions, then applicable source gates and
real compilation where available. Preserve the single manual Release-only
workflow and never dispatch without the owner's explicit approval. A ZIP,
test success and an actual independent gameplay frame are distinct outcomes.
For PC2008 follow pc2008_mod/docs/PC2008_RESUME.md; for matching follow
native_port/analysis/DECOMP_RESUME.md. Inspect workspace and private inventory
before materializing files; restore missing files only, never replace newer
work. Save verified new assets and checkpoint pointers before context limits.
