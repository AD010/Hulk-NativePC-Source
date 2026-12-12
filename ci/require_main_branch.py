#!/usr/bin/env python3
"""Fail closed unless this repository operation is running on main.

Locally, a named checkout of the main branch is required. In GitHub Actions,
the exact ref must be refs/heads/main and the event must be push or
workflow_dispatch. Pull-request refs and detached local checkouts are rejected.
"""
from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys
from typing import Mapping

ROOT = Path(__file__).resolve().parents[1]
EXPECTED_REPOSITORY = "AD010/Hulk-NativePC-Source"


def policy_error(environment: Mapping[str, str], local_branch: str) -> str | None:
    if environment.get("GITHUB_ACTIONS", "").lower() == "true":
        repository = environment.get("GITHUB_REPOSITORY", EXPECTED_REPOSITORY)
        if repository != EXPECTED_REPOSITORY:
            return f"unexpected repository {repository!r}; expected {EXPECTED_REPOSITORY!r}"
        ref = environment.get("GITHUB_REF", "")
        if ref != "refs/heads/main":
            return f"GitHub ref is {ref or '<unset>'!r}; only refs/heads/main is writable"
        event = environment.get("GITHUB_EVENT_NAME", "")
        if event not in {"push", "workflow_dispatch"}:
            return f"GitHub event {event or '<unset>'!r} is not permitted; use push or workflow_dispatch on main"
        return None

    if local_branch != "main":
        return (
            f"local checkout is {local_branch or '<detached HEAD>'!r}; "
            "switch to the latest main checkout. Feature/work/experiment branches are prohibited."
        )
    return None


def get_local_branch() -> str:
    result = subprocess.run(
        ["git", "-C", str(ROOT), "branch", "--show-current"],
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        raise RuntimeError("cannot determine the current Git branch: " + result.stderr.strip())
    return result.stdout.strip()


def main() -> int:
    try:
        error = policy_error(os.environ, get_local_branch())
    except (OSError, RuntimeError) as exc:
        print(f"[HULK/BRANCH-POLICY] FAIL: {exc}", file=sys.stderr)
        return 1
    if error:
        print(f"[HULK/BRANCH-POLICY] FAIL: {error}", file=sys.stderr)
        return 1
    print("[HULK/BRANCH-POLICY] PASS: repository operation is on main")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
