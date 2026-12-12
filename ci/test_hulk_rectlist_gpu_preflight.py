#!/usr/bin/env python3
"""Source-only transport and readback gate tests; no GPU or game data."""
import contextlib
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import urllib.error

import run_hulk_rectlist_gpu_preflight as gate

MARKERS = (gate.MARKER, gate.D32_MARKER, gate.FLOAT24_MARKER,
           gate.FLOAT24_RESOLVE_MARKER, gate.FLOAT24_RELAYOUT_MARKER,
           gate.FLOAT24_IMPLICIT_MARKER, gate.FLOAT24_INACTIVE_MARKER)


class PreflightTests(unittest.TestCase):
    def test_every_gpu_witness_is_required(self):
        output = '\n'.join(('llvmpipe (LLVM)', *MARKERS))
        self.assertTrue(gate.successful_readback(0, output))
        self.assertFalse(gate.successful_readback(1, output))
        self.assertFalse(gate.successful_readback(0, output.replace('llvmpipe', 'GPU')))
        for bad in ('Validation Error', 'SYNC-HAZARD-WRITE-AFTER-WRITE'):
            self.assertFalse(gate.successful_readback(0, output + '\n' + bad))
        for marker in MARKERS:
            with self.subTest(marker=marker):
                self.assertFalse(gate.successful_readback(0, output.replace(marker, '')))

    def test_diligent_color_codes_do_not_hide_exact_markers(self):
        output = '\n'.join(('llvmpipe (LLVM)', *('\x1b[39m' + m + '\x1b[0m' for m in MARKERS)))
        self.assertTrue(gate.successful_readback(0, output))
        self.assertFalse(gate.successful_readback(1, output))
        self.assertFalse(gate.successful_readback(0, output + '\n\x1b[91mValidation Error\x1b[0m'))
        self.assertFalse(gate.successful_readback(0, output.replace(MARKERS[0], MARKERS[0] + ' NOT')))
        self.assertFalse(gate.successful_readback(0, output.replace(MARKERS[0], 'not ' + MARKERS[0])))

    def test_dimension_qualified_relayout_markers_are_accepted(self):
        # The real Diligent fixture emits one line per image size, rather
        # than the unqualified aggregate marker used by other GPU phases.
        dimensions = ("16x16", "17x16", "16x17", "17x19", "15x13")
        lines = ["llvmpipe (LLVM 23.1.5, 256 bits)"]
        lines.extend(
            ("\\x1b[39m" if index == 0 else "") +
            f"{dimension}: {gate.FLOAT24_RELAYOUT_MARKER}"
            for index, dimension in enumerate(dimensions))
        lines.extend(marker for marker in MARKERS
                     if marker != gate.FLOAT24_RELAYOUT_MARKER)
        output = "\\n".join(lines)
        self.assertTrue(gate.successful_readback(0, output))
        self.assertFalse(gate.successful_readback(1, output))
        self.assertFalse(gate.has_required_marker(
            "15x13 : " + gate.FLOAT24_RELAYOUT_MARKER,
            gate.FLOAT24_RELAYOUT_MARKER))

    def test_gpu_failure_does_not_hide_later_phases(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            log = root / 'diagnostic.log'
            log.touch()
            observed = []
            def run(command, **kwargs):
                phase = command[-1]
                observed.append(phase)
                markers = dict(gate.PHASES)[phase]
                kwargs['stdout'].write(('llvmpipe\n' + '\n'.join('\x1b[39m' + m for m in markers) + '\n').encode())
                if phase == 'scene':
                    raise subprocess.TimeoutExpired(command, 120)
                if phase == 'relayout':
                    return subprocess.CompletedProcess(command, 1)
                return subprocess.CompletedProcess(command, 0)
            with mock.patch.object(gate.subprocess, 'run', side_effect=run):
                result = gate.run_readback_phases(root / 'test.exe', ['a', 'b'], root, {}, log)
            self.assertEqual(observed, [name for name, _ in gate.PHASES])
            self.assertEqual(result, [('scene', False), ('relayout', False),
                                      ('implicit-msaa', True), ('quantization', True), ('rectlist', True)])
            self.assertIn('[GPU SUMMARY] rectlist: PASS', log.read_text(encoding='utf-8'))

    def test_transient_transport_retries_and_verifies_digest(self):
        payload = b'authenticated fixture'
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'driver.zip'
            with mock.patch.object(gate.urllib.request, 'urlopen', side_effect=[
                    urllib.error.URLError('temporary DNS'), io.BytesIO(payload)]) as urlopen, \
                    mock.patch.object(gate.time, 'sleep') as sleep:
                gate.authenticated_download('https://invalid.test', path, hashlib.sha256(payload).hexdigest())
                self.assertEqual(urlopen.call_count, 2)
                sleep.assert_called_once_with(1)
            self.assertEqual(path.read_bytes(), payload)
            self.assertFalse(path.with_name('driver.zip.part').exists())

    def test_hash_mismatch_does_not_replace_existing_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'driver.zip'
            path.write_bytes(b'existing')
            with mock.patch.object(gate.urllib.request, 'urlopen', return_value=io.BytesIO(b'wrong')) as urlopen:
                with self.assertRaisesRegex(RuntimeError, 'fingerprint mismatch'):
                    gate.authenticated_download('https://invalid.test', path, '0' * 64)
                self.assertEqual(urlopen.call_count, 1)
            self.assertEqual(path.read_bytes(), b'existing')
            self.assertFalse(path.with_name('driver.zip.part').exists())

    def test_permanent_http_error_fails_without_retry(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'driver.zip'
            with mock.patch.object(gate.urllib.request, 'urlopen', side_effect=urllib.error.HTTPError(
                    'https://invalid.test', 404, 'missing', None, None)) as urlopen:
                with self.assertRaises(urllib.error.HTTPError):
                    gate.authenticated_download('https://invalid.test', path, '0' * 64)
                self.assertEqual(urlopen.call_count, 1)
            self.assertFalse(path.exists())
            self.assertFalse(path.with_name('driver.zip.part').exists())

    def test_main_retains_private_trace_and_reports_only_stage(self):
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / 'qa.log'
            def failed(args, output, stage):
                stage[0] = 'execute-vulkan-readback'
                gate.record_stage(output, stage[0])
                with output.open('a', encoding='utf-8') as f:
                    f.write('private GPU diagnostic\n')
                raise subprocess.TimeoutExpired('private command', 120)
            with mock.patch.object(gate, 'run_preflight', side_effect=failed), \
                    mock.patch.object(sys, 'argv', ['preflight', '--exe', 'test.exe', '--pack', 'pack.zip', '--log', str(log)]):
                with self.assertRaisesRegex(RuntimeError, 'failed at execute-vulkan-readback') as error:
                    gate.main()
            self.assertNotIn('private command', str(error.exception))
            content = log.read_text(encoding='utf-8')
            self.assertIn('private GPU diagnostic', content)
            self.assertIn('TimeoutExpired', content)
            self.assertIn('private command', content)


if __name__ == '__main__':
    unittest.main()
