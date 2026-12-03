"""Regression for the disjoint original-PC Data index merge."""
import hashlib
import os
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from assemble_pc_data import merge_indexes, equal_extent, verify_texture_superset, verify_preserved_prefix
from build_hulk_pc_bridge import parse_index, pack_index, pack_arc_footer, SHA256_PC_INDEX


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

    def test_extent_comparison(self):
        a=b'head'+b'a'*(9<<20)
        b=b'head'+b'prefix'+b'a'*(9<<20)
        self.assertTrue(equal_extent(a,4,b,10,len(a)-4))
        self.assertFalse(equal_extent(a,4,b[:-1]+b'z',10,len(a)-4))
        with self.assertRaises(ValueError):
            equal_extent(a,4,b,10,len(a))

    def test_texture_superset_checks_bytes_and_metadata(self):
        import struct
        def arc(records):
            data=bytearray(4);rows={};names={}
            for key,payload,name in records:
                rows[key]=(len(data),len(payload),0)
                names[key]=(name,b'\0'*8)
                data.extend(payload)
            end=len(data)
            data.extend(pack_arc_footer(rows,names,end))
            struct.pack_into('<I',data,0,end)
            return bytes(data),rows
        preview,pr=arc([(1,b'abc',b'original')])
        candidate,cr=arc([(2,b'extra',b'extra'),(1,b'abc',b'original')])
        verify_texture_superset(preview,pr,candidate,cr)
        for records in ([(1,b'abd',b'original')],[(1,b'abc',b'other')],
                        [(1,b'ab',b'original')],[(2,b'abc',b'original')]):
            candidate,cr=arc(records)
            with self.assertRaises(ValueError):
                verify_texture_superset(preview,pr,candidate,cr)

    def test_pinned_redirect_inventory(self):
        old={k:(4+k,1,0) for k in range(40)}
        new={k:(44+k,2,0) if k<39 else v for k,v in old.items()}
        src=b'head'+b'a'*40
        dst=src+b'b'*80
        verify_preserved_prefix('Textures',src,dst,old,new,44)
        with self.assertRaises(ValueError):
            verify_preserved_prefix('Textures',src,dst,old,{**new,0:old[0]},44)
        with self.assertRaises(ValueError):
            verify_preserved_prefix('Textures',src,dst,old,{**new,0:(3,2,0)},44)
        with self.assertRaises(ValueError):
            verify_preserved_prefix('Textures',src,dst[:4]+b'z'+dst[5:],old,new,44)

    def test_three_way_texture_merge(self):
        import struct
        def arc(payload):
            data=bytearray(4)+payload
            rows={1:(4,len(payload),0)}
            end=len(data)
            data.extend(pack_arc_footer(rows,{1:(b'original',b'\0'*8)},end))
            struct.pack_into('<I',data,0,end)
            return bytes(data),rows
        original,orr=arc(b'old')
        candidate,cr=arc(b'upgraded')
        verify_texture_superset(original,orr,candidate,cr,original,orr)
        verify_texture_superset(candidate,cr,candidate,cr,original,orr)
        preview,pr=arc(b'other override')
        with self.assertRaises(ValueError):
            verify_texture_superset(preview,pr,candidate,cr,original,orr)
        with self.assertRaises(ValueError):
            verify_texture_superset(original,orr,candidate,cr,original,None)

    @unittest.skipUnless(os.environ.get('HULK_PC_ORIGINAL_INDEX'), 'private original PC index required')
    def test_original_index(self):
        raw = Path(os.environ['HULK_PC_ORIGINAL_INDEX']).read_bytes()
        self.assertEqual(hashlib.sha256(raw).hexdigest(), SHA256_PC_INDEX)
        self.exercise(parse_index(raw))


if __name__ == '__main__':
    unittest.main()
