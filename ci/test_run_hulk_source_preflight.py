#!/usr/bin/env python3
"""Regression tests for the canonical source gate launcher (no private inputs)."""
import contextlib
import io
import os
import re
from pathlib import Path
import subprocess
import sys
import unittest
from unittest import mock

import run_hulk_source_preflight as gate


def step(name, body='          python ci/test_example.py\n'):
    return '      - name: ' + name + '\n        shell: pwsh\n        run: |\n' + body


def fixture():
    return ('jobs:\n  build:\n    steps:\n' +
            ''.join(step(name) for name in gate.STEPS) +
            step('Private step', '          PRIVATE_SENTINEL\n') +
            '  other_job:\n    steps: []\n')


class SourceGateTests(unittest.TestCase):
    def test_exact_release_steps_and_no_private_work(self):
        scripts = gate.source_steps(fixture())
        self.assertEqual([name for name, _ in scripts], list(gate.STEPS))
        self.assertTrue(all(body == 'python ci/test_example.py\n' for _, body in scripts))
        actual = gate.source_steps(gate.WORKFLOW.read_text(encoding='utf-8'))
        self.assertIn('python ci/test_hulk_native_eor_link_coverage.py', actual[1][1])
        self.assertIn('python ci/verify_hulk_release.py --config-only', actual[0][1])
        self.assertIn('git ls-files', actual[0][1])
        for _, body in actual:
            for forbidden in ('gh release download', 'HULK_PRIVATE_REPO_TOKEN', 'gh release upload'):
                self.assertNotIn(forbidden, body)

    def test_manual_targets_match_isolated_workflow_jobs(self):
        workflow = gate.WORKFLOW.read_text(encoding='utf-8')
        header, jobs = workflow.split('\njobs:\n', 1)

        # The direct XEXRecomp option is explicitly compile-QA only; it is
        # not the default and must remain isolated from the visual baseline.
        options = re.findall(r'(?m)^          - ([a-z_0-9]+)$', header)
        self.assertEqual(options, [
            'xbox_xexrecomp_qa',
            'xbox_nativepc_legacy',
            'pc2008_asi',
        ])
        self.assertRegex(header, r'(?m)^        default: xbox_nativepc_legacy$')

        job_targets = {
            'build': 'xbox_nativepc_legacy',
            'xexrecomp': 'xbox_xexrecomp_qa',
            'pc2008_asi': 'pc2008_asi',
        }
        job_ids = re.findall(r'(?m)^  ([a-z_0-9]+):[ \t]*$', jobs)
        self.assertEqual(job_ids, list(job_targets))
        for job_id, target in job_targets.items():
            match = re.search(
                r'(?ms)^  ' + re.escape(job_id) +
                r':[ \t]*\n(.*?)(?=^  [\w-]+:[ \t]*\n|\Z)',
                jobs,
            )
            self.assertIsNotNone(match, job_id)
            self.assertIn(f"inputs.target == '{target}'", match.group(1))

        # A user-requested remote build may arm exactly one marker-only
        # push on main. The ordinary workflow remains manual.
        if re.search(r'(?m)^  push:', header):
            self.assertEqual(len(re.findall(r'(?m)^  push:', header)), 1)
            self.assertIn("  push:\n    branches: [main]\n"
                          "    paths: ['ci/hulk-release-request-2026-11-30.txt']\n", header)
            self.assertIn("github.event.head_commit.message == 'Owner-requested one-time Windows Release 2026-12-09 after 408 native corrections'", jobs)
        else:
            self.assertNotIn("github.event.head_commit.message ==", jobs)
        self.assertIn('workflow_dispatch:', header)
        self.assertIn('native_port/tests/native_input_map_test.cpp', jobs)
        self.assertIn('stage_sm3_runtime_bank.py --download $work --gamma $gamma', jobs)

    def test_invalid_layout_fails_closed(self):
        source = fixture()
        for invalid in (source.replace(gate.STEPS[0], 'renamed'),
                        source.replace('shell: pwsh', 'shell: bash', 1),
                        source.replace('          python', '        python', 1),
                        source.replace('python ci/test_example.py', '$' + '{{ secrets.TOKEN }}', 1),
                        source.replace('      - name: Private step', step(gate.STEPS[0]) + '      - name: Private step')):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                gate.source_steps(invalid)

    def test_exit_status_and_no_later_step_on_failure(self):
        for statuses, expected in (([7], 7), ([0, 9], 9), ([0, 0], 0)):
            observed = []
            def fake_run(args, **kwargs):
                script = Path(args[-1]).read_text(encoding='utf-8')
                observed.append(script)
                self.assertEqual(kwargs['cwd'], gate.ROOT)
                self.assertEqual(kwargs['env']['GITHUB_WORKSPACE'], str(gate.ROOT))
                self.assertTrue(script.startswith("$ErrorActionPreference = 'Stop'\n"))
                self.assertIn('exit $LASTEXITCODE', script)
                return subprocess.CompletedProcess(args, statuses[len(observed)-1])
            with self.subTest(statuses=statuses), \
                 mock.patch.object(sys, 'argv', ['source-gate']), \
                 mock.patch.dict(os.environ, {'GITHUB_WORKSPACE': '/stale-checkout'}), \
                 mock.patch.object(gate.shutil, 'which', return_value='pwsh'), \
                 mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(gate.main(), expected)
                self.assertEqual(len(observed), len(statuses))

    def test_missing_powershell_does_not_report_success(self):
        with mock.patch.object(sys, 'argv', ['source-gate']), \
             mock.patch.object(gate.shutil, 'which', return_value=None), \
             contextlib.redirect_stderr(io.StringIO()):
            self.assertNotEqual(gate.main(), 0)


if __name__ == '__main__':
    unittest.main()
