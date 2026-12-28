#!/usr/bin/env python3
"""Run the exact source-only preflight step from the historical Windows Release workflow.

This gate deliberately extracts only the source/build-entrypoint validation step.
It does not download private game inputs or build/package the game application.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / '.github/workflows/hulk-free-windows.yml'
JOB = 'build'
STEP = 'Preflight actual Release config and source-only package tests'
STEPS = (STEP,)


def source_steps(workflow):
    job = re.search(
        r'(?ms)^  ' + re.escape(JOB) + r':[ \t]*\n(.*?)(?=^  [\w-]+:[ \t]*\n|\Z)',
        workflow,
    )
    if not job:
        raise ValueError('Windows Release workflow job not found: ' + JOB)

    pattern = (
        r'(?ms)^      - name: ' + re.escape(STEP)
        + r'[ \t]*\n(.*?)(?=^      - |\Z)'
    )
    matches = re.findall(pattern, job.group(1))
    if len(matches) != 1:
        raise ValueError('Expected exactly one Windows Release source step: ' + STEP)

    lines = matches[0].splitlines()
    if lines[:2] != ['        shell: pwsh', '        run: |']:
        raise ValueError('Unsupported Windows Release source-step metadata: ' + STEP)

    body = lines[2:]
    if not body or any(line.strip() and not line.startswith('          ') for line in body):
        raise ValueError('Invalid Windows Release source-step script indentation: ' + STEP)

    script = '\n'.join(line[10:] if line.strip() else '' for line in body).rstrip() + '\n'
    if not script.strip() or ('$' + '{{') in script:
        raise ValueError('Empty or expression-dependent Windows Release source step: ' + STEP)

    lowered = script.casefold()
    forbidden = ('gh release download', 'gh release upload', 'hulk_private_repo_token')
    if any(token in lowered for token in forbidden):
        raise ValueError('Windows Release source step unexpectedly contains private release operations')
    return [(STEP, script)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--list', action='store_true', help='print the exact source script without running it')
    args = parser.parse_args()
    try:
        scripts = source_steps(WORKFLOW.read_text(encoding='utf-8'))
        if args.list:
            for name, script in scripts:
                print(name + '\n' + script)
            return 0

        # Enforce the same shared-main policy before tests or PowerShell run.
        for check in (
            'require_main_branch.py',
            'test_main_branch_policy.py',
            'test_run_hulk_source_preflight.py',
        ):
            result = subprocess.run(
                [sys.executable, str(ROOT / 'ci' / check)], cwd=ROOT, check=False,
            )
            if result.returncode:
                return result.returncode

        pwsh = shutil.which('pwsh')
        if not pwsh:
            raise ValueError('PowerShell 7 (pwsh) is required for the historical Windows Release source gate')

        env = dict(os.environ)
        env['GITHUB_WORKSPACE'] = str(ROOT)
        env['PATH'] = str(Path(sys.executable).parent) + os.pathsep + env.get('PATH', '')

        with tempfile.TemporaryDirectory(prefix='hulk-source-gate-') as directory:
            env['RUNNER_TEMP'] = directory
            for index, (name, script) in enumerate(scripts):
                print('[HULK/SOURCE-GATE] ' + name, flush=True)
                path = Path(directory) / f'preflight-{index}.ps1'
                wrapped = (
                    "$ErrorActionPreference = 'Stop'\n"
                    + script
                    + "\nif ((Test-Path -LiteralPath variable:\\LASTEXITCODE)) { exit $LASTEXITCODE }\n"
                )
                path.write_text(wrapped, encoding='utf-8')
                result = subprocess.run(
                    [pwsh, '-NoLogo', '-NoProfile', '-NonInteractive', '-File', str(path)],
                    cwd=ROOT, env=env, check=False,
                )
                if result.returncode:
                    return result.returncode

        print('[HULK/SOURCE-GATE] canonical Windows Release source checks passed', flush=True)
        return 0
    except (OSError, ValueError) as error:
        print('[HULK/SOURCE-GATE] ' + str(error), file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
