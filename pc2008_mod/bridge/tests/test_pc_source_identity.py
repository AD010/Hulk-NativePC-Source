from pathlib import Path
import sys
import tempfile
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import pc_source_identity as p


class SourceIdentity(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.data = Path(self.temp.name) / 'Data'
        self.data.mkdir()
        self.index = self.data / 'index.ind'
        for name in p.BASE_NAMES | p.ARC_NAMES:
            (self.data / name).write_bytes(name.encode())
        self.files = [{'path': 'HulkBridge/Data/MODELS.ARC'},
                      {'path': 'HulkBridge/shaders/PS_example.bin'}]
        self.names = p.required_sources(self.files)
        self.pins = p.snapshot(self.index, self.data, self.names)

    def test_all_consumed_sources_verified(self):
        self.assertEqual(self.names, p.BASE_NAMES | p.ARC_NAMES)
        p.verify(self.index, self.data, self.names, self.pins)
        self.assertEqual(p.required_sources([]), p.BASE_NAMES)
        self.assertEqual(p.required_sources([{'path': 'HulkBridge/Data/SHADEREF.ARC'}]),
                         p.BASE_NAMES | {'SHADEREF.ARC'})

    def test_changed_source_rejected(self):
        for name in self.names:
            path = self.data / name
            old = path.read_bytes()
            path.write_bytes(bytes(x ^ 1 for x in old))
            with self.assertRaisesRegex(ValueError, 'differs'):
                p.verify(self.index, self.data, self.names, self.pins)
            path.write_bytes(old)
        p.verify(self.index, self.data, self.names, self.pins)

    def test_manifest_cannot_omit_duplicate_or_escape(self):
        for pins in (None, [], self.pins[:-1], self.pins + self.pins[:1],
                     [dict(self.pins[0], path='../external.arc')] + self.pins[1:],
                     [dict(self.pins[0], sha256='g' * 64)] + self.pins[1:]):
            with self.assertRaisesRegex(ValueError, 'fingerprints'):
                p.verify(self.index, self.data, self.names, pins)
        with self.assertRaisesRegex(ValueError, 'inventory'):
            p.snapshot(self.index, self.data, p.BASE_NAMES | {'../external.arc'})

    def test_symlink_rejected(self):
        target = self.data / 'MODELS.ARC'
        target.unlink()
        try:
            target.symlink_to(self.data / 'TEXTURES.ARC')
        except OSError:
            self.skipTest('symlink privilege unavailable')
        with self.assertRaisesRegex(ValueError, 'source type'):
            p.verify(self.index, self.data, self.names, self.pins)


if __name__ == '__main__':
    unittest.main()
