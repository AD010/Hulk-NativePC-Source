# Single-branch collaboration policy

**Canonical writable branch: `main`. No other branch is an approved work target.**

This rule applies to every ChatGPT conversation, coding agent, automation, IDE assistant, human contributor and workstream in this repository: NativePC recompilation, original PC2008 Bridge, XEX/PC reverse engineering, tests, documentation and build maintenance.

## Required workflow

1. Read `AGENTS.md`, this file and `HULK_CONTINUITY_INDEX.md` before editing.
2. Fetch the latest `main` and inspect its current HEAD and working tree before starting.
3. Make all repository changes directly on `main`. Commit coherent changes to `main`; do not create or switch to task-specific refs.
4. Immediately before each write, re-read the current `main` HEAD. The new commit must have that exact HEAD as its parent, and the ref update must use an expected-HEAD/lease check.
5. If another conversation advances `main`, stop the stale write, fetch the new HEAD, inspect the intervening diff and re-apply only the still-needed changes. Never force-push, reset, overwrite, or move `main` backwards.
6. Keep commits small enough to be reviewed and independently reverted. A conversation must not assume exclusive ownership of the shared branch.

## Prohibited by default

- Creating, pushing, checking out or updating feature, fix, work, experiment, agent, chat-specific or temporary branches.
- Creating worktrees or forks as an alternative place to develop repository changes.
- Opening pull requests to merge ordinary work into `main`.
- Creating parallel workflows, duplicate repositories or copied project trees.
- Moving unreviewed experiments into the production source tree or using a separate branch to avoid source gates.

No agent may make an exception on its own. A different ref may be used only if the repository owner explicitly changes this policy for a named operation. The default for future work remains direct changes to `main`.

## Experiments and parallel investigations

Experiments must not create branches. Keep a narrowly scoped, opt-in diagnostic or prototype under the existing `native_port/dev/` or `ci/` layout on `main`, with tests, an explicit disable-by-default build option and a clear removal/promotion decision. Prefer temporary files outside the repository for disposable experiments. Do not introduce a second renderer, workflow or build pipeline merely to test an idea.

Parallel chats share the same `main`. Before every commit they must compare their base with current `main`; a stale patch is not allowed to overwrite newer work. If two changes conflict, serialize them by re-fetching and applying the second change on top of the first.

## Workstream boundary

`pc2008_mod/` remains a separate original-PC/D3D9 project and must not be mixed with the Xbox 360 NativePC recomp. It is nevertheless maintained on the same `main` branch. A task scoped to NativePC must leave the PC2008 Bridge files unchanged unless the owner explicitly includes them in that task.

## Historical refs

Existing non-`main` refs are historical/legacy references, not permitted destinations for new work. Do not revive them or push new commits to them. Delete a historical ref only after confirming it has no open PR, no unique unmerged work, and no active parallel-session dependency. Preserve its useful content in `main` before removal.

## Enforcement

- `ci/require_main_branch.py` is the executable guard.
- `ci/run_hulk_source_preflight.py` and `native_port/BUILD_WINDOWS.ps1` call the guard before running.
- The existing GitHub Actions jobs already require `github.ref == 'refs/heads/main'`; keep that restriction.
- Do not add a second workflow or change the existing manual Release approval policy to enforce this rule.

A source change is not complete until the repository instructions, guard and tests still agree with this policy.
