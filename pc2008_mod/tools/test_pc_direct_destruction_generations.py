import hashlib
import struct
import unittest
from pathlib import Path
from pc_direct_destruction_generations import select_generation


class GenerationTests(unittest.TestCase):
    def test_legacy_default(self):
        self.assertEqual(select_generation(None), (10, None))
        self.assertEqual(select_generation(None, 10), (10, None))
        self.assertEqual(select_generation('overlay')[0], 11)

    def test_generations_and_mismatch(self):
        for number, models, qd, closures in ((11, 2279, 2400, 181), (12, 2415, 2468, 258), (13, 2442, 2483, 273), (14, 2542, 2535, 326), (15, 2556, 2542, 334), (16, 2561, 2544, 336), (17, 2563, 2546, 338)):
            n, row = select_generation('overlay', number)
            self.assertEqual((n, row.models, row.quickdatas, row.closures), (number, models, qd, closures))
            self.assertEqual(set(row.files), {'index.ind', 'MODELS.ARC', 'QUICKDAT.ARC', 'HAVOKS.ARC'})
            self.assertEqual(set(row.owner_banks), {'HSM3WIR2.bin', ('HSM3OW10.bin' if number == 17 else f'HSM3OWN{number-7}.bin')})
            self.assertTrue(all(len(s) == 64 for s in (*row.files.values(), *row.owner_banks.values())))
            with self.assertRaises(ValueError): select_generation(None, number)
        for n in (0, 8, 9, 10, 18, 19):
            with self.assertRaises(ValueError): select_generation('overlay', n)
        for n in (0, 8, 9, 15, 16, 17):
            with self.assertRaises(ValueError): select_generation(None, n)

    def test_distinct_and_immutable(self):
        rows = [select_generation('overlay', n)[1] for n in (11, 12, 13, 14, 15, 16, 17)]
        for filename in ('index.ind', 'MODELS.ARC', 'QUICKDAT.ARC'):
            self.assertEqual(len({r.files[filename] for r in rows}), 7)
        self.assertEqual(len({r.files['HAVOKS.ARC'] for r in rows}), 1)
        with self.assertRaises(TypeError): rows[0].files['index.ind'] = rows[1].files['index.ind']


if __name__ == '__main__':
    unittest.main()
