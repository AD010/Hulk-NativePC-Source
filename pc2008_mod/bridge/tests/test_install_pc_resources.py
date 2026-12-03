import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import install_pc_resources as m
import pc_source_identity as source_identity


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def dummy_dll():
    data = bytearray(256)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 60, 64)
    data[64:68] = b'PE\0\0'
    struct.pack_into('<H', data, 68, 0x14c)
    struct.pack_into('<HH', data, 86, 0x2000, 0x10b)
    return bytes(data)


class InstallResources(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name).resolve()
        self.game, self.candidate, self.preview = [self.root / n for n in ('game', 'candidate', 'preview')]
        put(self.game / 'HULK.EXE', b'synthetic executable fixture')
        pin = patch.object(m, 'EXE_SHA', m.digest(self.game / 'HULK.EXE'))
        pin.start(); self.addCleanup(pin.stop)
        for n in m.MODULES[:2]:
            put(self.candidate / n, dummy_dll())
        put(self.candidate / 'HulkPC.ini', b'default')
        (self.candidate / 'manifest.json').write_text(json.dumps({
            'architecture': 'PE32/i386', 'build_tests': 'CTest succeeded in Release',
            'visual_game_acceptance': False, 'files': [m.entry(self.candidate, n) for n in m.MODULES]}))
        put(self.preview / m.PREVIEW_INI, b'resource preview')
        sidecar = self.preview / 'HulkBridge'
        put(sidecar / 'Data/index.ind', b'index')
        put(sidecar / 'Data/TEXTURES.ARC', b'converted resources')
        put(sidecar / 'HulkBridge.map', b'HULKBRIDGE-PC-world-v1\nindex.ind\nTEXTURES.ARC\n')
        put(sidecar / 'world_report.json', b'{}')
        put(sidecar / ('textures/' + '0' * 64 + '.dds'), b'synthetic DDS')
        self.report = self.preview / 'resource_preview.json'
        put(self.game / 'Data/index.ind', b'original PC index')
        put(self.game / 'Data/TEXTURES.ARC', b'original game ARC')
        files = m.preview_files(self.preview)
        pc_data = self.game / 'Data'
        self.report.write_text(json.dumps({'format': 'HulkPC-resource-preview-v1',
            'live_game_verified': False, 'installed': False, 'files': files,
            'source_files': source_identity.snapshot(pc_data / 'index.ind', pc_data,
                                                     source_identity.required_sources(files))}))
        put(self.game / 'HulkPC.ini', b'user settings')
        put(self.game / 'd3d9.dll', b'existing DXVK')
        put(self.game / 'HulkBridge/Xbox360/INDEX.IND', b'private previous sidecar')

    def test_install_restore_preserves_existing_sidecar(self):
        backup = m.install(self.candidate, self.preview, self.game)
        self.assertEqual((self.game / 'HulkPC.ini').read_bytes(), b'resource preview')
        self.assertEqual((self.game / 'HulkBridge/Data/TEXTURES.ARC').read_bytes(), b'converted resources')
        self.assertEqual((backup / 'HulkBridge/Xbox360/INDEX.IND').read_bytes(), b'private previous sidecar')
        self.assertEqual((self.game / 'Data/TEXTURES.ARC').read_bytes(), b'original game ARC')
        self.assertEqual((self.game / 'd3d9.dll').read_bytes(), b'existing DXVK')
        m.restore(backup)
        self.assertEqual((self.game / 'HulkPC.ini').read_bytes(), b'user settings')
        self.assertEqual((self.game / 'HulkBridge/Xbox360/INDEX.IND').read_bytes(), b'private previous sidecar')
        self.assertFalse((self.game / 'HulkPC.asi').exists())
        self.assertFalse((self.game / 'dinput8.dll').exists())
        self.assertTrue((backup / 'restored.json').is_file())

    def test_tampered_preview_and_unknown_module_are_rejected(self):
        put(self.preview / 'HulkBridge/Data/TEXTURES.ARC', b'edited')
        with self.assertRaises(ValueError): m.install(self.candidate, self.preview, self.game)
        put(self.preview / 'HulkBridge/Data/TEXTURES.ARC', b'converted resources')
        put(self.game / 'dinput8.dll', b'unrelated loader')
        with self.assertRaises(ValueError): m.install(self.candidate, self.preview, self.game)
        self.assertEqual((self.game / 'dinput8.dll').read_bytes(), b'unrelated loader')
        self.assertEqual((self.game / 'HulkPC.ini').read_bytes(), b'user settings')

    def test_mismatched_original_arc_and_legacy_preview_refused(self):
        arc = self.game / 'Data/TEXTURES.ARC'
        put(arc, b'changed original ARC')
        with self.assertRaisesRegex(ValueError, 'differs'):
            m.install(self.candidate, self.preview, self.game)
        self.assertFalse(list(self.game.glob('HulkPC_backup_*')))
        self.assertEqual((self.game / 'HulkPC.ini').read_bytes(), b'user settings')
        put(arc, b'original game ARC')
        report = json.loads(self.report.read_text())
        del report['source_files']
        self.report.write_text(json.dumps(report))
        with self.assertRaisesRegex(ValueError, 'fingerprints'):
            m.install(self.candidate, self.preview, self.game)
        self.assertFalse((self.game / 'HulkPC.asi').exists())

    def test_source_change_during_staging_refused(self):
        copyfile = m.shutil.copyfile
        def mutate(source, target, *args, **kwargs):
            result = copyfile(source, target, *args, **kwargs)
            if Path(target).name == 'HulkPC.asi':
                put(self.game / 'Data/index.ind', b'changed during staging')
            return result
        with patch.object(m.shutil, 'copyfile', mutate):
            with self.assertRaisesRegex(ValueError, 'differs'):
                m.install(self.candidate, self.preview, self.game)
        self.assertFalse(list(self.game.glob('.hulkpc-stage-*')))
        self.assertFalse(list(self.game.glob('HulkPC_backup_*')))
        self.assertEqual((self.game / 'HulkPC.ini').read_bytes(), b'user settings')
        self.assertEqual((self.game / 'HulkBridge/Xbox360/INDEX.IND').read_bytes(), b'private previous sidecar')

    def test_restore_refuses_user_edits(self):
        backup = m.install(self.candidate, self.preview, self.game)
        put(self.game / 'HulkPC.ini', b'user edit')
        with self.assertRaises(ValueError): m.restore(backup)
        self.assertEqual((self.game / 'HulkPC.ini').read_bytes(), b'user edit')
        self.assertTrue((backup / 'HulkBridge/Xbox360/INDEX.IND').is_file())

    def test_incomplete_map_rejected(self):
        put(self.preview / 'HulkBridge/HulkBridge.map', b'HULKBRIDGE-PC-world-v1\nindex.ind\nMODELS.ARC\n')
        with self.assertRaises(ValueError): m.preview_files(self.preview)
        put(self.preview / 'HulkBridge/HulkBridge.map', b'HULKBRIDGE-PC-world-v1\r\nindex.ind\r\nTEXTURES.ARC\r\n')
        with self.assertRaises(ValueError): m.preview_files(self.preview)

    def test_move_failure_restores_originals(self):
        rename = Path.rename
        failed = False
        def reject_once(source, target):
            nonlocal failed
            if not failed and source.parent.name.startswith('.hulkpc-stage-') and source.name == 'HulkPC.asi':
                failed = True
                raise OSError('synthetic publication failure')
            return rename(source, target)
        with patch.object(Path, 'rename', reject_once):
            with self.assertRaises(OSError): m.install(self.candidate, self.preview, self.game)
        self.assertTrue(failed)
        self.assertEqual((self.game / 'HulkPC.ini').read_bytes(), b'user settings')
        self.assertEqual((self.game / 'HulkBridge/Xbox360/INDEX.IND').read_bytes(), b'private previous sidecar')
        self.assertFalse((self.game / 'HulkPC.asi').exists())
        self.assertFalse((self.game / 'dinput8.dll').exists())
        self.assertFalse(list(self.game.glob('HulkPC_backup_*/restore.json')))


if __name__ == '__main__': unittest.main()
