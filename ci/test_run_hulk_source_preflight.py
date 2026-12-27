#!/usr/bin/env python3
"""Regression tests for the canonical NativePC source-gate launcher."""
import contextlib
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import unittest
from unittest import mock

import run_hulk_source_preflight as gate


def step(name, body='          python ci/test_example.py\n', shell='pwsh'):
    return (
        '      - name: ' + name + '\n'
        + '        shell: ' + shell + '\n'
        + '        run: |\n'
        + body
    )


def fixture():
    return (
        'name: fixture\njobs:\n  native_host:\n    steps:\n'
        + step(gate.STEP, '          $ErrorActionPreference = \'Stop\'\n          python ci/test_example.py\n')
        + step('Private download', '          gh release download private.zip\n')
        + '  build:\n    steps: []\n'
    )


class SourceGateTests(unittest.TestCase):
    def test_extracts_only_the_native_port_source_step(self):
        scripts = gate.source_steps(fixture())
        self.assertEqual([name for name, _ in scripts], [gate.STEP])
        self.assertEqual(scripts[0][1], "$ErrorActionPreference = 'Stop'\npython ci/test_example.py\n")
        self.assertNotIn('gh release download', scripts[0][1])

    def test_current_workflow_step_is_exact_and_has_no_private_operations(self):
        actual = gate.source_steps(gate.WORKFLOW.read_text(encoding='utf-8'))
        self.assertEqual(len(actual), 1)
        body = actual[0][1]
        for required in (
            'python ci/test_hulk_nativepc_zero_xbox_workflow.py',
            'python ci/test_hulk_verify_usa_original_shader_effects.py',
        ):
            self.assertIn(required, body)
        for forbidden in ('gh release download', 'gh release upload', 'HULK_PRIVATE_REPO_TOKEN'):
            self.assertNotIn(forbidden, body)

    def test_current_manual_targets_match_the_jobs(self):
        workflow = gate.WORKFLOW.read_text(encoding='utf-8')
        header, jobs = workflow.split('\njobs:\n', 1)
        self.assertEqual(
            re.findall(r"^          - ([a-z_0-9]+)$", header, re.M),
            ['pc2008_asi'],
        )
        self.assertEqual(
            re.findall(r"^  ([a-z_0-9]+): *$", jobs, re.M),
            ['native_host', 'pc2008_asi'],
        )
        self.assertIn('default: pc2008_asi', header)
        self.assertNotIn("inputs.target == 'native_port'", jobs)
        self.assertNotIn("inputs.target == 'xbox_nativepc'", jobs)
        self.assertIn("inputs.target == 'pc2008_asi'", jobs)
        self.assertNotIn('source_preflight', header)

    def test_invalid_layout_fails_closed(self):
        source = fixture()
        invalid = (
            source.replace(gate.STEP, 'renamed step', 1),
            source.replace('shell: pwsh', 'shell: bash', 1),
            source.replace('          python ci/test_example.py', '        python ci/test_example.py', 1),
            source.replace('python ci/test_example.py', '$' + '{{ secrets.TOKEN }}', 1),
            source.replace(
                '      - name: Private download',
                '      - name: ' + gate.STEP,
                1,
            ),
        )
        for candidate in invalid:
            with self.subTest(candidate=candidate), self.assertRaises(ValueError):
                gate.source_steps(candidate)

    def test_list_mode_prints_the_exact_script_without_running_tools(self):
        output = io.StringIO()
        with mock.patch.object(sys, 'argv', ['source-gate', '--list']), \
             mock.patch.object(gate.subprocess, 'run') as run, \
             contextlib.redirect_stdout(output):
            self.assertEqual(gate.main(), 0)
        run.assert_not_called()
        self.assertIn(gate.STEP + '\n', output.getvalue())
        self.assertIn('python ci/test_hulk_nativepc_zero_xbox_workflow.py', output.getvalue())

    def test_exit_status_and_runner_environment_are_preserved(self):
        for status in (0, 9):
            power_shell_scripts = []
            policy_checks = []

            def fake_run(args, **kwargs):
                self.assertEqual(kwargs['cwd'], gate.ROOT)
                if args[0] == sys.executable:
                    policy_checks.append(Path(args[1]).name)
                    return subprocess.CompletedProcess(args, 0)

                script = Path(args[-1]).read_text(encoding='utf-8')
                power_shell_scripts.append(script)
                self.assertEqual(kwargs['env']['GITHUB_WORKSPACE'], str(gate.ROOT))
                self.assertTrue(Path(kwargs['env']['RUNNER_TEMP']).is_dir())
                self.assertTrue(script.startswith("$ErrorActionPreference = 'Stop'\n"))
                self.assertIn('exit $LASTEXITCODE', script)
                return subprocess.CompletedProcess(args, status)

            with self.subTest(status=status), \
                 mock.patch.object(sys, 'argv', ['source-gate']), \
                 mock.patch.object(gate.shutil, 'which', return_value='pwsh'), \
                 mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(gate.main(), status)
            self.assertEqual(
                policy_checks,
                ['require_main_branch.py', 'test_main_branch_policy.py', 'test_run_hulk_source_preflight.py'],
            )
            self.assertEqual(len(power_shell_scripts), 1)

    def test_branch_policy_failure_stops_before_powershell(self):
        calls = []

        def fake_run(args, **kwargs):
            calls.append(args)
            return subprocess.CompletedProcess(args, 17)

        with mock.patch.object(sys, 'argv', ['source-gate']), \
             mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
             mock.patch.object(gate.shutil, 'which', return_value='pwsh'), \
             contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(gate.main(), 17)
        self.assertEqual(len(calls), 1)

    def test_missing_powershell_does_not_report_success(self):
        def fake_run(args, **kwargs):
            return subprocess.CompletedProcess(args, 0)

        with mock.patch.object(sys, 'argv', ['source-gate']), \
             mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
             mock.patch.object(gate.shutil, 'which', return_value=None), \
             contextlib.redirect_stderr(io.StringIO()):
            self.assertNotEqual(gate.main(), 0)


if __name__ == '__main__':
    unittest.main()
, header),
            ['pc2008_asi'],
        )
        self.assertEqual(
            re.findall(r'(?m)^  ([a-z_0-9]+):[ \t]*
    def test_invalid_layout_fails_closed(self):
        source = fixture()
        invalid = (
            source.replace(gate.STEP, 'renamed step', 1),
            source.replace('shell: pwsh', 'shell: bash', 1),
            source.replace('          python ci/test_example.py', '        python ci/test_example.py', 1),
            source.replace('python ci/test_example.py', '$' + '{{ secrets.TOKEN }}', 1),
            source.replace(
                '      - name: Private download',
                '      - name: ' + gate.STEP,
                1,
            ),
        )
        for candidate in invalid:
            with self.subTest(candidate=candidate), self.assertRaises(ValueError):
                gate.source_steps(candidate)

    def test_list_mode_prints_the_exact_script_without_running_tools(self):
        output = io.StringIO()
        with mock.patch.object(sys, 'argv', ['source-gate', '--list']), \
             mock.patch.object(gate.subprocess, 'run') as run, \
             contextlib.redirect_stdout(output):
            self.assertEqual(gate.main(), 0)
        run.assert_not_called()
        self.assertIn(gate.STEP + '\n', output.getvalue())
        self.assertIn('native_port/BUILD_WINDOWS.ps1', output.getvalue())

    def test_exit_status_and_runner_environment_are_preserved(self):
        for status in (0, 9):
            power_shell_scripts = []
            policy_checks = []

            def fake_run(args, **kwargs):
                self.assertEqual(kwargs['cwd'], gate.ROOT)
                if args[0] == sys.executable:
                    policy_checks.append(Path(args[1]).name)
                    return subprocess.CompletedProcess(args, 0)

                script = Path(args[-1]).read_text(encoding='utf-8')
                power_shell_scripts.append(script)
                self.assertEqual(kwargs['env']['GITHUB_WORKSPACE'], str(gate.ROOT))
                self.assertTrue(Path(kwargs['env']['RUNNER_TEMP']).is_dir())
                self.assertTrue(script.startswith("$ErrorActionPreference = 'Stop'\n"))
                self.assertIn('exit $LASTEXITCODE', script)
                return subprocess.CompletedProcess(args, status)

            with self.subTest(status=status), \
                 mock.patch.object(sys, 'argv', ['source-gate']), \
                 mock.patch.object(gate.shutil, 'which', return_value='pwsh'), \
                 mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(gate.main(), status)
            self.assertEqual(
                policy_checks,
                ['require_main_branch.py', 'test_main_branch_policy.py', 'test_run_hulk_source_preflight.py'],
            )
            self.assertEqual(len(power_shell_scripts), 1)

    def test_branch_policy_failure_stops_before_powershell(self):
        calls = []

        def fake_run(args, **kwargs):
            calls.append(args)
            return subprocess.CompletedProcess(args, 17)

        with mock.patch.object(sys, 'argv', ['source-gate']), \
             mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
             mock.patch.object(gate.shutil, 'which', return_value='pwsh'), \
             contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(gate.main(), 17)
        self.assertEqual(len(calls), 1)

    def test_missing_powershell_does_not_report_success(self):
        def fake_run(args, **kwargs):
            return subprocess.CompletedProcess(args, 0)

        with mock.patch.object(sys, 'argv', ['source-gate']), \
             mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
             mock.patch.object(gate.shutil, 'which', return_value=None), \
             contextlib.redirect_stderr(io.StringIO()):
            self.assertNotEqual(gate.main(), 0)


if __name__ == '__main__':
    unittest.main()
, jobs),
            ['native_host', 'pc2008_asi'],
        )
        self.assertIn('default: pc2008_asi', header)
        self.assertNotIn("inputs.target == 'native_port'", jobs)
        self.assertNotIn("inputs.target == 'xbox_nativepc'", jobs)
        self.assertIn("inputs.target == 'pc2008_asi'", jobs)
        self.assertNotIn('source_preflight', header)

    def test_invalid_layout_fails_closed(self):
        source = fixture()
        invalid = (
            source.replace(gate.STEP, 'renamed step', 1),
            source.replace('shell: pwsh', 'shell: bash', 1),
            source.replace('          python ci/test_example.py', '        python ci/test_example.py', 1),
            source.replace('python ci/test_example.py', '$' + '{{ secrets.TOKEN }}', 1),
            source.replace(
                '      - name: Private download',
                '      - name: ' + gate.STEP,
                1,
            ),
        )
        for candidate in invalid:
            with self.subTest(candidate=candidate), self.assertRaises(ValueError):
                gate.source_steps(candidate)

    def test_list_mode_prints_the_exact_script_without_running_tools(self):
        output = io.StringIO()
        with mock.patch.object(sys, 'argv', ['source-gate', '--list']), \
             mock.patch.object(gate.subprocess, 'run') as run, \
             contextlib.redirect_stdout(output):
            self.assertEqual(gate.main(), 0)
        run.assert_not_called()
        self.assertIn(gate.STEP + '\n', output.getvalue())
        self.assertIn('native_port/BUILD_WINDOWS.ps1', output.getvalue())

    def test_exit_status_and_runner_environment_are_preserved(self):
        for status in (0, 9):
            power_shell_scripts = []
            policy_checks = []

            def fake_run(args, **kwargs):
                self.assertEqual(kwargs['cwd'], gate.ROOT)
                if args[0] == sys.executable:
                    policy_checks.append(Path(args[1]).name)
                    return subprocess.CompletedProcess(args, 0)

                script = Path(args[-1]).read_text(encoding='utf-8')
                power_shell_scripts.append(script)
                self.assertEqual(kwargs['env']['GITHUB_WORKSPACE'], str(gate.ROOT))
                self.assertTrue(Path(kwargs['env']['RUNNER_TEMP']).is_dir())
                self.assertTrue(script.startswith("$ErrorActionPreference = 'Stop'\n"))
                self.assertIn('exit $LASTEXITCODE', script)
                return subprocess.CompletedProcess(args, status)

            with self.subTest(status=status), \
                 mock.patch.object(sys, 'argv', ['source-gate']), \
                 mock.patch.object(gate.shutil, 'which', return_value='pwsh'), \
                 mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(gate.main(), status)
            self.assertEqual(
                policy_checks,
                ['require_main_branch.py', 'test_main_branch_policy.py', 'test_run_hulk_source_preflight.py'],
            )
            self.assertEqual(len(power_shell_scripts), 1)

    def test_branch_policy_failure_stops_before_powershell(self):
        calls = []

        def fake_run(args, **kwargs):
            calls.append(args)
            return subprocess.CompletedProcess(args, 17)

        with mock.patch.object(sys, 'argv', ['source-gate']), \
             mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
             mock.patch.object(gate.shutil, 'which', return_value='pwsh'), \
             contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(gate.main(), 17)
        self.assertEqual(len(calls), 1)

    def test_missing_powershell_does_not_report_success(self):
        def fake_run(args, **kwargs):
            return subprocess.CompletedProcess(args, 0)

        with mock.patch.object(sys, 'argv', ['source-gate']), \
             mock.patch.object(gate.subprocess, 'run', side_effect=fake_run), \
             mock.patch.object(gate.shutil, 'which', return_value=None), \
             contextlib.redirect_stderr(io.StringIO()):
            self.assertNotEqual(gate.main(), 0)


if __name__ == '__main__':
    unittest.main()
