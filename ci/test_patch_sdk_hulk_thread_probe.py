#!/usr/bin/env python3
import unittest
import subprocess
import sys
import tempfile
from pathlib import Path
from patch_sdk_hulk_thread_probe import (patch_text, INCLUDE, NAMESPACE, CREATE, AFFINITY,
                                        patch_host_affinity, HOST_AFFINITY, HOST_AFFINITY_NEW)

class TestCpuThreadProbe(unittest.TestCase):
    def test_source_patch_noninvasive_idempotent(self):
        source = '\n'.join([INCLUDE, NAMESPACE, CREATE, AFFINITY])
        result, changed = patch_text(source)
        self.assertTrue(changed)
        self.assertIn('REXCVAR_DEFINE_BOOL(hulk_guest_thread_probe, false', result)
        self.assertIn('if (XSUCCEEDED(result)', result)
        self.assertIn('thread->SetAffinity(affinity);', result)
        self.assertIn('REXKRNL_IMPORT_RESULT("ExCreateThread"', result)
        self.assertEqual(patch_text(result), (result, False))
        self.assertEqual(result.count('thread->SetAffinity(affinity);'), 1)
        self.assertEqual(result.count('REXCVAR_DEFINE_BOOL(hulk_guest_thread_probe'), 1)
    def test_host_affinity_policy(self):
        source = '#include <atomic>\n' + HOST_AFFINITY
        result, changed = patch_host_affinity(source)
        self.assertTrue(changed)
        self.assertEqual(result, '#include <atomic>\n' + HOST_AFFINITY_NEW)
        self.assertEqual(patch_host_affinity(result), (result, False))
        self.assertLess(result.index('if (REXCVAR_GET(ignore_thread_affinities)) return;'),
                        result.index('logical_processor_count()'))
        for invalid in ('wrong', HOST_AFFINITY, source + source):
            with self.assertRaises(ValueError):
                patch_host_affinity(invalid)
    def test_policy_cli_never_installs_guest_observer(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            source = sdk / "src/system/xthread.cpp"
            source.parent.mkdir(parents=True)
            source.write_text('#include <atomic>\n' + HOST_AFFINITY, encoding="utf-8")
            # The observer's source is deliberately absent. This succeeds
            # only when the production CLI takes the policy-only branch.
            command = [sys.executable, str(Path(__file__).with_name("patch_sdk_hulk_thread_probe.py")),
                       str(sdk), "--affinity-policy"]
            for _ in range(2):
                subprocess.run(command, check=True, capture_output=True, text=True)
                self.assertEqual(source.read_text(encoding="utf-8"),
                                 '#include <atomic>\n' + HOST_AFFINITY_NEW)
            self.assertFalse((sdk / "src/kernel/xboxkrnl/xboxkrnl_threading.cpp").exists())

    def test_wrong_sdk_fails_closed(self):
        for text in ('wrong version', INCLUDE + NAMESPACE + CREATE,
                     INCLUDE + NAMESPACE + CREATE + AFFINITY + 'HULK/CPU-THREAD-PROBE'):
            with self.assertRaises(ValueError):
                patch_text(text)

if __name__ == '__main__':
    unittest.main()
