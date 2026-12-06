import json
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile

from analyze_hulk_cloud_dump import analyze, compact, gfx_calls, minidump, log_summary


class DumpAnalysis(unittest.TestCase):
    def test_startup_chronology(self):
        data = '\n'.join([
            r'[NtCreateFile] FAILED: C:\private\SEGA.USM status 0xc000000f',
            r'[NtCreateFile] FAILED: C:\private\OTHER.USM status 0xc000000f',
            'frame=84 not presented: Unsupported original scalar color space',
            '[HULK/QA-FRONTEND-OWNER] state=entered',
            '[HULK/QA-FRONTEND] mode=title yes=false',
            '[HULK/QA-FRONTEND-OWNER] state=left',
        ])
        r = log_summary(data)
        self.assertEqual(r['startup_events'], [
            {'line': 1, 'kind': 'intro_file_missing', 'movie': 'SEGA'},
            {'line': 3, 'kind': 'frame_rejected', 'frame': 84},
            {'line': 4, 'kind': 'frontend', 'state': 'entered'},
            {'line': 5, 'kind': 'frontend', 'state': 'title'},
            {'line': 6, 'kind': 'frontend', 'state': 'left'},
        ])
        self.assertNotIn('private', str(r))
        self.assertEqual(r['first_frame'], {'Unsupported original scalar color space': 84})
        self.assertEqual(r['startup_events_omitted'], 0)

    def test_frontend_vm_requests_are_bounded_and_not_commits(self):
        line = ('[HULK/EOR-VM-STATE-R] calls={} original_native=0x8264C798 '
                'guest_LR=0x825EA100 VM_r3=0x40001000 frame=0x40002000 '
                'input_owner=0x40003000 output_owner=0x40004000 '
                'vm_state_before=0x00000000 vm_state_requested=0x1697A118 '
                'complete_ppc_source_chain=true; owner_page=UIWidget_FrontendMenu '
                'owner_object=0x40005000 owner_definition=0x82012340 '
                'owner_key=0x01020304; not native Pause Settings event')
        lines = [line.format(i) for i in range(50)]
        lines.append(line.format(50).replace('chain=true', 'chain=false'))
        lines.append(line.format(51).replace('1697A118', '00000001'))
        lines.append(line.format(52).replace('UIWidget_FrontendMenu', 'UIPage_Pause_Settings'))
        lines.append(line.format(53).replace('8264C798', '8264C79C'))
        summary = log_summary('\n'.join(lines))
        r = summary['frontend_state_requests']
        self.assertEqual((r['count'], r['complete_title_requests'], r['omitted']), (52, 50, 20))
        self.assertEqual([e['call'] for e in r['events']], list(range(16)) + list(range(36, 52)))
        self.assertFalse(r['events'][-2]['complete_chain'])
        self.assertEqual(r['events'][-1]['requested'], '0x00000001')
        self.assertEqual(log_summary('')['frontend_state_requests']['events'], [])
        self.assertEqual(summary['startup_events'], [])

    def test_bounded_startup_events(self):
        r = log_summary('\n'.join(f'frame={i} not presented: target' for i in range(100)))
        self.assertEqual(r['startup_event_count'], 100)
        self.assertEqual(r['startup_events_omitted'], 36)
        self.assertEqual([e['frame'] for e in r['startup_events']], list(range(32)) + list(range(68, 100)))
        self.assertEqual(r['rejections'], {'target': 100})
        self.assertEqual(log_summary('')['startup_events'], [])

    def test_private_zip(self):
        with tempfile.TemporaryDirectory() as temp:
            p = Path(temp) / 'report.zip'
            with zipfile.ZipFile(p, 'w') as z:
                z.writestr('status.json', '{"source_sha":"synthetic","resolved_eor_frames":0}')
                z.writestr('case/incredible_hulk_001.log', 'frame=20 not presented: target\nframe=21 not presented: target\n')
                z.writestr('case/eor-rejected-20.json', '{"failure":{"command":7},"commands":[]}')
                z.writestr('gfxrecon-game-failure/info.stdout.txt', 'Total frames: 0\nTotal graphics pipelines: 0\n')
                z.writestr('gfxrecon-probe/info.stdout.txt', 'Total frames: 1\n')
                z.writestr('gfxrecon-game-failure/capture.jsonl', '{"index":8,"function":{"name":"vkCreateDevice","return":"VK_SUCCESS"}}\n')
                z.writestr('never-extract.bin', b'\x00\x01')
            report = analyze(p)
            self.assertEqual(report['logs']['case/incredible_hulk_001.log']['first_frame'], {'target': 20})
            self.assertEqual(report['rejected_frames']['case/eor-rejected-20.json']['failure']['command'], 7)
            self.assertEqual(report['gfx_info']['gfxrecon-game-failure/info.stdout.txt']['frames'], 0)
            self.assertEqual(report['gfx_info']['gfxrecon-probe/info.stdout.txt']['frames'], 1)
            self.assertEqual(report['gfx_calls']['gfxrecon-game-failure/capture.jsonl']['draws'], 0)
            self.assertFalse(report['skipped'])

    def test_input_failure_survives_without_game_logs(self):
        with tempfile.TemporaryDirectory() as temp:
            p = Path(temp)
            status = {"state": "failed", "stage": "drive_download",
                      "attempts": [{"attempt": 1, "exit_code": 1, "final_bytes": 0}],
                      "expected_bytes": 5814940958}
            (p / "input-status.json").write_text(json.dumps(status), encoding="utf-8")
            report = compact(analyze(p))
            self.assertIsNone(report["status"])
            self.assertEqual(report["input_status"], status)
            self.assertEqual(report["logs"], {})
            self.assertEqual(report["rejected_frames"], {})

    def test_loading_timeline(self):
        commands = [{'index': i, 'kind': kind, 'draw': None,
                     'gpr': [1, i, 0, 0, 0, 0, 0, 0]}
                    for i, kind in enumerate((3, 4, 7, 8, 3, 4, 9))]
        frame = {'draw_count': 0, 'command_count': 7, 'omitted_commands': 0,
                 'failure': None, 'commands': commands}
        report = {'status': {}, 'logs': {}, 'crash_metadata': {}, 'rejected_frames': {'case': frame}}
        result = compact(report)['rejected_frames']['case']
        self.assertEqual(result['loading_timeline'], commands)
        self.assertTrue(result['loading_timeline_complete'])
        self.assertEqual(result['focus'], [])
        self.assertEqual(result['resolve_dependencies'], [])
        frame['omitted_commands'] = 1
        self.assertFalse(compact(report)['rejected_frames']['case']['loading_timeline_complete'])
        frame['omitted_commands'] = 0
        frame['commands'] = list(reversed(commands))
        self.assertFalse(compact(report)['rejected_frames']['case']['loading_timeline_complete'])
        frame['commands'] = [{'index': i, 'kind': 3, 'draw': None} for i in range(100)]
        frame['command_count'] = 100
        result = compact(report)['rejected_frames']['case']
        self.assertEqual([c['index'] for c in result['loading_timeline']], list(range(32)) + list(range(68, 100)))
        self.assertFalse(result['loading_timeline_complete'])
        frame['draw_count'] = 1
        self.assertNotIn('loading_timeline', compact(report)['rejected_frames']['case'])

    def test_compact_focus(self):
        frame = {'sequence': 78, 'reason': 'projection', 'failure': {'draw': 7},
                 'commands': [{'index': 1, 'draw': None},
                              {'index': 2, 'draw': 0}, {'index': 3, 'draw': 7, 'effect': 123}]}
        report = {'status': {}, 'logs': {}, 'crash_metadata': {}, 'rejected_frames': {'case': frame}}
        result = compact(report)['rejected_frames']['case']
        self.assertEqual(result['focus'], [frame['commands'][2]])
        self.assertEqual(result['total_sampled_commands'], 3)
        self.assertNotIn('commands', result)

    def test_trace(self):
        data = '\n'.join(json.dumps(row) for row in [
            {'header': {}},
            {'index': 1, 'function': {'name': 'vkCmdDrawIndexed'}},
            {'index': 2, 'function': {'name': 'vkQueuePresentKHR', 'return': 'VK_ERROR_DEVICE_LOST'}},
        ]) + '\n{partial'
        r = gfx_calls(data)
        self.assertEqual((r['draws'], r['presents'], r['malformed_lines']), (1, 1, 1))
        self.assertEqual(r['errors'][0]['result'], 'VK_ERROR_DEVICE_LOST')

    def test_minidump(self):
        buf = bytearray(512)
        struct.pack_into('<4sIII', buf, 0, b'MDMP', 0xa793, 2, 32)
        struct.pack_into('<III', buf, 32, 6, 168, 64)
        struct.pack_into('<III', buf, 44, 4, 112, 232)
        struct.pack_into('<IIIIQQI', buf, 64, 7, 0, 0xc0000005, 0, 0, 0x1020, 2)
        struct.pack_into('<I', buf, 232, 1)
        struct.pack_into('<QIIII', buf, 236, 0x1000, 0x100, 0, 0, 344)
        name = r'C:\private\incredible_hulk.exe'.encode('utf-16-le')
        struct.pack_into('<I', buf, 344, len(name))
        buf[348:348+len(name)] = name
        with tempfile.TemporaryDirectory() as temp:
            p = Path(temp) / 'crash.dmp'
            p.write_bytes(buf)
            r = minidump(p)
            self.assertEqual((r['thread'], r['code'], r['module'], r['module_offset']),
                             (7, '0xc0000005', 'incredible_hulk.exe', '0x20'))
            struct.pack_into('<I', buf, 40, 0xfffffff0)
            p.write_bytes(buf)
            with self.assertRaises(ValueError):
                minidump(p)


if __name__ == '__main__':
    unittest.main()
