"""Optional original-corpus regression; never embeds private shader bytes."""
import os
import sys
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_source_contract import audit


@unittest.skipUnless(os.environ.get('HULK_SM3_SOURCE_BANK'), 'private original source bank required')
class SourceContractTests(unittest.TestCase):
    def setUp(self):
        self.bank = zipfile.ZipFile(os.environ['HULK_SM3_SOURCE_BANK'])
        self.addCleanup(self.bank.close)

    def test_full_original_corpus(self):
        report = audit(self.bank)
        self.assertEqual((report['effects'], report['effects_with_shaders']), (233, 231))
        self.assertEqual((len(report['shaders']), len(report['pairs'])), (5194, 2597))
        self.assertEqual(report['register_end_exclusive'],
                         {'VS:2':151, 'PS:2':66, 'PS:3':8, 'PS:0':16, 'VS:3':1})
        self.assertEqual(report['special_lowering'],
                         {'bool_in_float_register':128, 'vertex_texture_format_and_lod':1})
        self.assertEqual(report['compiled_d3d9'], 0)
        self.assertFalse(report['runtime_verified'])

    def test_corruption_rejected(self):
        original = self.bank
        targets = ('manifest.json', 'HEORMAT2.bin',
                   next(n for n in original.namelist() if n.startswith('Xenos/')),
                   next(n for n in original.namelist() if n.endswith('.effect.bin')))
        for target in targets:
            class Corrupt:
                def namelist(self):
                    return original.namelist()
                def read(self, name):
                    data = original.read(name)
                    return bytes([data[0]^1])+data[1:] if name == target else data
            with self.subTest(target=target), self.assertRaises(ValueError):
                audit(Corrupt())

    def test_duplicate_members_rejected(self):
        original = self.bank
        class Duplicate:
            def namelist(self):
                return original.namelist()+['manifest.json']
        with self.assertRaisesRegex(ValueError, 'duplicate ZIP member'):
            audit(Duplicate())


if __name__ == '__main__':
    unittest.main()
