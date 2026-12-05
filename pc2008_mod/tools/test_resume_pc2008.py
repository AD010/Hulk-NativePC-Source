import hashlib
import io
import json
from pathlib import Path
import tarfile
import tempfile
import unittest
from resume_pc2008 import resume


class ResumeTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name); self.root = self.base / 'working'; self.root.mkdir()
        self.manifest = self.base / 'inventory.json'; self.archive = self.base / 'research.tar.gz'
        self.data = b'original recovered data'
        self.row = dict(path='sub/data.bin', size=len(self.data), sha256=hashlib.sha256(self.data).hexdigest(), kind='research')
        self.write_manifest([self.row]); self.write_archive(self.row['path'], self.data)

    def write_manifest(self, rows):
        self.manifest.write_text(json.dumps({'format':'HulkPC-private-resume-v1','files':rows}))

    def write_archive(self, name, data):
        with tarfile.open(self.archive, 'w:gz') as t:
            info = tarfile.TarInfo(name); info.size = len(data); t.addfile(info, io.BytesIO(data))

    def run_resume(self):
        return resume(self.manifest, self.root, self.archive, restore=True)

    def test_missing_only(self):
        result = self.run_resume(); self.assertEqual(result['restored'], ['sub/data.bin'])
        result = self.run_resume(); self.assertEqual(result['verified'], ['sub/data.bin']); self.assertEqual(result['restored'], [])

    def test_newer_file_kept(self):
        self.run_resume(); path = self.root / self.row['path']; path.write_bytes(b'newer work')
        result = self.run_resume(); self.assertEqual(result['mismatch'], [self.row['path']]); self.assertEqual(path.read_bytes(), b'newer work')

    def test_corrupt_bytes(self):
        self.write_archive(self.row['path'], b'x' * len(self.data))
        with self.assertRaises(ValueError): self.run_resume()
        self.assertFalse((self.root / self.row['path']).exists()); self.assertFalse(list(self.root.rglob('.resume-*')))

    def test_traversal(self):
        self.write_archive('../outside.bin', self.data)
        with self.assertRaises(ValueError): self.run_resume()
        self.assertFalse((self.base / 'outside.bin').exists())

    def test_duplicate_manifest(self):
        self.write_manifest([self.row, self.row])
        with self.assertRaises(ValueError): self.run_resume()

    def test_directory_symlink(self):
        outside = self.base / 'outside'; outside.mkdir()
        try: (self.root / 'sub').symlink_to(outside, target_is_directory=True)
        except OSError: self.skipTest('symlink unavailable')
        with self.assertRaises(ValueError): self.run_resume()
        self.assertFalse((outside / 'data.bin').exists())


if __name__ == '__main__': unittest.main()
