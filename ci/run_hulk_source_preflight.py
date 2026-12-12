#!/usr/bin/env python3
"""Run the existing NativePC Release source gate without private assets/build.

The Release workflow is the canonical command list. Extract its two literal
PowerShell steps, fail closed on layout changes, and preserve exit codes.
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
STEPS = (
    'Preflight actual Release config and source-only package tests',
    'Verify all source-only EoR regressions before private downloads and C++ compilation',
)


def source_steps(workflow):
    job = re.search(r'(?ms)^  build:[ \t]*\n(.*?)(?=^  [\w-]+:[ \t]*\n|\Z)', workflow)
    if not job:
        raise ValueError('NativePC build job not found')
    scripts = []
    for name in STEPS:
        pattern = r'(?ms)^      - name: ' + re.escape(name) + r'[ \t]*\n(.*?)(?=^      - |\Z)'
        matches = re.findall(pattern, job.group(1))
        if len(matches) != 1:
            raise ValueError('Expected exactly one Release step: ' + name)
        lines = matches[0].splitlines()
        if lines[:2] != ['        shell: pwsh', '        run: |']:
            raise ValueError('Unsupported Release step metadata: ' + name)
        body = lines[2:]
        if not body or any(line.strip() and not line.startswith('          ') for line in body):
            raise ValueError('Invalid Release script indentation: ' + name)
        script = '\n'.join(line[10:] if line.strip() else '' for line in body).rstrip() + '\n'
        if not script.strip() or '${{' in script:
            raise ValueError('Empty or expression-dependent source step: ' + name)
        scripts.append((name, script))
    return scripts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--list', action='store_true', help='print exact source scripts without running')
    args = parser.parse_args()
    try:
        scripts = source_steps(WORKFLOW.read_text(encoding='utf-8'))
        if args.list:
            for name, script in scripts:
                print(name + '\n' + script)
            return 0
        # Enforce the same single-branch rule as the Windows build entrypoint.
        for check in ('require_main_branch.py', 'test_main_branch_policy.py'):
            result = subprocess.run(
                [sys.executable, str(ROOT / 'ci' / check)], cwd=ROOT, check=False,
            )
            if result.returncode:
                return result.returncode
        pwsh = shutil.which('pwsh')
        if not pwsh:
            raise ValueError('PowerShell 7 (pwsh) is required for the identical Windows Release gate')
        env = dict(os.environ)
        # The canonical Release script reads this Actions variable. Bind
        # it to the checkout actually being tested, also outside Actions.
        env['GITHUB_WORKSPACE'] = str(ROOT)
        # Prefer the Python installation used to launch this gate.
        env['PATH'] = str(Path(sys.executable).parent) + os.pathsep + env.get('PATH', '')
        with tempfile.TemporaryDirectory(prefix='hulk-source-gate-') as directory:
            for index, (name, script) in enumerate(scripts):
                print('[HULK/SOURCE-GATE] ' + name, flush=True)
                path = Path(directory) / f'preflight-{index}.ps1'
                path.write_text("$ErrorActionPreference = 'Stop'\n" + script + '\nif ((Test-Path -LiteralPath variable:\\LASTEXITCODE)) { exit $LASTEXITCODE }\n', encoding='utf-8')
                result = subprocess.run([pwsh, '-NoLogo', '-NoProfile', '-NonInteractive', '-File', str(path)], cwd=ROOT, env=env, check=False)
                if result.returncode:
                    return result.returncode
        print('[HULK/SOURCE-GATE] all canonical source checks passed', flush=True)
        return 0
    except (OSError, ValueError) as error:
        print('[HULK/SOURCE-GATE] ' + str(error), file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
