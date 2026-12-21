# No-repeat protocol — mandatory for all agents

This file prevents lost progress from being recreated because of a new chat, model, machine, empty workspace or missing temporary path.

## Before any extraction, decompilation, conversion or large test run

1. Fetch current `main` HEAD in both [public source](https://github.com/AD010/Hulk-NativePC-Source) and [private evidence](https://github.com/AD010/hulk-cloud).
2. Read [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md) and the relevant workstream resume.
3. Search the private repository's dated research folders and manifests for the newest compatible artifact/checkpoint.
4. Search the ChatGPT Library for the newest handoff, especially numbered Retail Bridge handoffs.
5. Inspect local/runner caches and existing generated outputs if accessible. A missing local copy does not mean the data is missing from private storage.
6. Verify exact source identity, manifest and SHA-256 before reuse.

## Re-execution is allowed only when

- A concrete defect in the prior result is demonstrated.
- A dependency, ABI, source image or required input has changed and invalidated the evidence.
- An indispensable integration regression cannot be answered from existing evidence.
- The original result is corrupt or its provenance/hash fails verification.

Record the reason, exact scope, old artifact identity and new output identity. Do not rerun a complete extraction or regenerate an entire bank to answer a narrow question.

## Evidence persistence

Every material new result must be stored in the correct repository/checkpoint before ending the work:
- public repository: source, tests, non-proprietary documentation and metadata-only locators;
- private repository: XEX/XEXP, mapped images, proprietary archives/banks, game-derived binary outputs, private captures and manifests.

Record SHA-256, source commit, tool/version, exact command, test cases and results, evidence level, known limitations and next unresolved item. Update the relevant resume and [HULK_CONTINUITY_INDEX.md](HULK_CONTINUITY_INDEX.md).

## Collaboration and writes

- Read [BRANCH_POLICY.md](BRANCH_POLICY.md). Only `main` is writable; no feature branches/worktrees/duplicate repositories/force pushes/resets.
- Re-fetch `main` before each write and preserve concurrent commits. Never overwrite a changed file from a stale snapshot.
- Do not create a second workflow or dispatch expensive Release jobs without owner approval.
- Do not weaken tests, delete failing assertions, skip failures, add placeholders or hide unresolved behavior behind hooks.
