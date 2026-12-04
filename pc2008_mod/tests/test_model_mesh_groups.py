"""Sequential original mesh group boundaries and source palette regressions."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from model_mesh_groups import read, extended_half_lanes
from stage_sm3_geometry import decode, xenos_half_to_float
import numpy as np
import math


def fixture(order, *, material=0, suffix=0, bad_index=False, infinity=False):
    out=bytearray(struct.pack(order+'fI',1.0,2))
    # An empty group is serialized before a populated group. Both own bounds.
    for group_id, count in ((2,0),(7,1)):
        out.extend(struct.pack(order+'i6fIB',group_id,0,0,0,1,1,1,0,1))
        out.extend(struct.pack(order+'II',0x12345678,count))
        if not count:continue
        if order=='>':
            decl=bytes.fromhex('0200000c2e05001400050100');stride=24
        else:
            decl=bytes.fromhex('0200000c0305001c040a00');stride=32
        out.extend(struct.pack(order+'I3B',material,3,stride,0)+decl)
        if order=='>':out.extend((3).to_bytes(3,'big')+struct.pack('>I',3))
        else:out.extend(struct.pack('<II',3,3))
        out.extend(struct.pack(order+'3H',0,1,3 if bad_index else 2))
        for i in range(3):
            out.extend(struct.pack(order+'3f',float(i==1),float(i==2),0))
            if order=='>':out.extend(struct.pack('>4Hf',0x7c00 if infinity and i==0 else 0,0,0,0,float(i)))
            else:out.extend(bytes(20))
        out.extend(struct.pack(order+'3HI',2,2,5,suffix))
    end=len(out);out.extend(bytes(48))
    return bytes(out),end


class ModelMeshGroups(unittest.TestCase):
    def test_both_platforms_and_empty_group(self):
        for order in ('<','>'):
            raw,end=fixture(order);actual,groups=read(raw,0,order,1)
            self.assertEqual(actual,end);self.assertEqual(groups[0]['meshes'],[])
            group=groups[1];self.assertEqual(group['group_id'],7)
            self.assertEqual(group['aux_words'],[0x12345678]);mesh=group['meshes'][0]
            self.assertEqual(mesh['bone_palette'],[2,5]);self.assertEqual(mesh['material_index'],0)
            self.assertEqual((mesh['vertices'],mesh['indices']),(3,3))
            if order=='>':self.assertEqual(decode(raw,mesh['source_offset'])[0],mesh['vertex_end'])

    def test_reject_bad_material_index_and_suffix(self):
        for order in ('<','>'):
            for kwargs in ({'material':1},{'suffix':1},{'bad_index':True}):
                with self.assertRaises(ValueError):read(fixture(order,**kwargs)[0],0,order,1)

    def test_reject_truncated_or_wrong_scale(self):
        raw,_=fixture('>')
        for bad in (raw[:-49],b'\0'*4+raw[4:]):
            with self.assertRaises(ValueError):read(bad,0,'>',1)

    def test_extended_half_uv_is_finite_and_not_clamped(self):
        raw,_=fixture('>',infinity=True);_,groups=read(raw,0,'>',1);mesh=groups[1]['meshes'][0]
        self.assertEqual(extended_half_lanes(raw,mesh),(1,0,0,0))
        decoded=decode(raw,mesh['source_offset'])
        self.assertEqual(struct.unpack_from('<f',decoded[5],12)[0],65536.0)

    def test_all_65536_xenos_half_bit_patterns(self):
        bits=np.arange(65536,dtype=np.uint16)
        expected=[]
        for b in map(int,bits):
            exponent=(b>>10)&31;fraction=b&1023
            value=math.ldexp(fraction, -24) if exponent==0 else math.ldexp(1+fraction/1024,exponent-15)
            expected.append(math.copysign(value,-1 if b&0x8000 else 1))
        expected=np.array(expected,dtype='<f4')
        self.assertTrue(np.array_equal(xenos_half_to_float(bits).view('<u4'),expected.view('<u4')))
        self.assertTrue(np.isfinite(expected).all())
        self.assertEqual(float(expected[0x7fff]),131008.0)
        self.assertEqual(float(expected[0xffff]),-131008.0)
        # Ordinary finite IEEE values retain the exact previous float bits.
        normal=bits[(bits&0x7c00)!=0x7c00]
        self.assertTrue(np.array_equal(xenos_half_to_float(normal).view('<u4'),normal.view(np.float16).astype('<f4').view('<u4')))


if __name__=='__main__':unittest.main()
