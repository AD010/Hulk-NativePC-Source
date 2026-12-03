"""Regression for the disjoint original-PC Data index merge."""
import hashlib
import os
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from assemble_pc_data import merge_indexes
from build_hulk_pc_bridge import parse_index, pack_index, SHA256_PC_INDEX


def fixture():
    names = ['Models', 'Textures', 'ShaderEffects', 'Havoks', 'HavokMopps', 'Objects']
    names += ['Fixture%d' % i for i in range(20)]
    return [(name, {1:(4, 12, 0)}) for name in names]


def changed(base, names):
    return [(name, {**rows, 0xffffffff:(10000000,12,0)} if name in names else dict(rows))
            for name, rows in base]


class DirectDataMerge(unittest.TestCase):
    def exercise(self, base):
        graphics = {'Models', 'Textures'}
        physics = {'Havoks', 'HavokMopps'}
        g, p = changed(base, graphics), changed(base, physics)
        result = merge_indexes(base, [(g, graphics), (p, physics)])
        self.assertEqual(parse_index(pack_index(result)), result)
        for name, rows in base:
            self.assertEqual(len(dict(result)[name]), len(rows)+(name in graphics | physics))
        for invalid in ([(g, {'Models'})], [(g, graphics), (g, graphics)],
                        [(list(reversed(g)), graphics)],
                        [([(name, {} if name == 'Models' else rows) for name, rows in base], {'Models'})]):
            with self.assertRaises(ValueError):
                merge_indexes(base, invalid)

    def test_disjoint_generation_and_rejections(self):
        self.exercise(fixture())

    @unittest.skipUnless(os.environ.get('HULK_PC_ORIGINAL_INDEX'), 'private original PC index required')
    def test_original_index(self):
        raw = Path(os.environ['HULK_PC_ORIGINAL_INDEX']).read_bytes()
        self.assertEqual(hashlib.sha256(raw).hexdigest(), SHA256_PC_INDEX)
        self.exercise(parse_index(raw))


if __name__ == '__main__':
    unittest.main()
