"""Source bank and native profile boundary tests; no compiler is mocked as FXC."""
import os
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from compile_sm3_spirv import check_native, load, spirv_stage
from sm3_alpha_variants import instructions, specialize_alpha


def words(*w):
    return struct.pack('<%dI' % len(w), *w)


class Sm3Boundaries(unittest.TestCase):
    def test_native_token_boundary(self):
        # A comment containing END-like payload cannot terminate the stream.
        vs = words(0xfffe0300, 0x0001fffe, 0xffff, 0xffff)
        check_native(vs, 1)
        for bad, stage in ((vs, 2), (vs[:-4], 1), (vs+words(0), 1),
                           (words(0xfffe0200, 0x0001fffe, 0xffff, 0xffff), 1),
                           (words(0xfffe0300, 0x0009fffe, 0, 0xffff), 1)):
            with self.assertRaises(ValueError):
                check_native(bad, stage)

    def test_spirv_stage(self):
        code = words(0x07230203, 0x10000, 0, 2, 0, 0x0005000f, 0, 1, 0x6e69616d, 0)
        spirv_stage(code, 1)
        for bad, stage in ((code, 2), (code[:-4], 1), (code+code[20:], 1)):
            with self.assertRaises(ValueError):
                spirv_stage(bad, stage)

    @unittest.skipUnless(os.environ.get('HULK_PRIVATE_OFFLINE_PACK'), 'private original pack required')
    def test_real_bank(self):
        modules, pairs = load(Path(os.environ['HULK_PRIVATE_OFFLINE_PACK']))
        self.assertEqual(len(modules), 5194)
        self.assertEqual(len(pairs), 2597)
        self.assertEqual(sum(stage==1 for stage, _ in modules.values()), 2597)
        self.assertEqual(sum(stage==2 for stage, _ in modules.values()), 2597)

    @unittest.skipUnless(os.environ.get('HULK_PRIVATE_OFFLINE_PACK'), 'private original pack required')
    def test_real_alpha_variants(self):
        modules, _ = load(Path(os.environ['HULK_PRIVATE_OFFLINE_PACK']))
        count = 0
        for stage, code in modules.values():
            if stage != 2:
                continue
            source = [(op,a) for _,op,a in instructions(code)]
            variants = [specialize_alpha(code, enabled) for enabled in (False, True)]
            self.assertNotEqual(*variants)
            for variant in variants:
                spirv_stage(variant, 2)
                changed = [(old,new) for old,new in zip(source,[(op,a) for _,op,a in instructions(variant)]) if old != new]
                self.assertEqual(len(changed), 1)
                self.assertEqual((changed[0][0][0],changed[0][1][0]),(199,83))
                self.assertEqual(changed[0][0][1][:2],changed[0][1][1][:2])
                with self.assertRaises(ValueError):
                    specialize_alpha(variant, False)
            count += 1
        self.assertEqual(count, 2597)


if __name__=='__main__':unittest.main()
