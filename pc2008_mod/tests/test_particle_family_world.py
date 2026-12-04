"""Regression for exact authored sibling admission and append-only archives."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
from stage_pc_particle_family import sibling_projection, BIG, SMALL
from particle_material_witnesses import convert
from merge_particle_family_world import preserve, world
from test_particle_material_witnesses import fixture


def effect(order,small=False,*,changed_texture=False,changed_identity=False):
    name=b'pcl_prop_concrete_sml_01' if small else b'pcl_prop_concrete_big_01'
    result=bytearray((b'\x01\0\0\0\0\0' if order=='<' else b'\0\x01\0\0\0\0')+name+b'\0')
    result.extend(struct.pack(order+'III',0,0,5))
    for i in range(5):
        texture=123+i+(100 if changed_texture and i==0 else 0)
        extra=(456,0,0) if i<4 else (0,0,0)
        _,raw=fixture(order,0x20800000,texture,extra,1 if order=='>' and i<4 else 0)
        emitter=bytearray(raw[raw.index(0,6)+13:-24])
        ident=100+i+(10 if small and i==4 else 0)+(50 if changed_identity and i==0 else 0)
        struct.pack_into(order+'I',emitter,0,ident);result.extend(emitter)
    result.extend(bytes(24));return bytes(result)


def archive(records):
    out=bytearray(4);rows={};names={}
    for k,raw,name in records:
        rows[k]=(len(out),len(raw),0);names[k]=(name,bytes(8));out.extend(raw)
    end=len(out);out.extend(world.pack_arc_footer(rows,names,end));struct.pack_into('<I',out,0,end)
    return bytes(out),rows


class ConcreteFamily(unittest.TestCase):
    def test_typed_family_projection(self):
        pc=effect('<');xb=effect('>');small=effect('>',True)
        mapping,proof=sibling_projection(pc,xb,small)
        self.assertEqual(len(mapping),5);self.assertEqual(len(proof),4)
        native,_=convert(small,SMALL,mapping,{0x20800000},set(range(123,128)),set())
        self.assertEqual(native,effect('<',True))

    def test_reject_other_texture_or_emitter_identity(self):
        for kwargs in ({'changed_texture':True},{'changed_identity':True}):
            with self.assertRaises(ValueError):sibling_projection(effect('<'),effect('>'),effect('>',True,**kwargs))

    def test_append_preserves_records_and_metadata(self):
        old,orows=archive([(1,b'abc',b'original')]);new,nrows=archive([(1,b'abc',b'original'),(2,b'def',b'new')])
        preserve(old,orows,new,nrows)
        for rows in ([(1,b'abd',b'original'),(2,b'def',b'new')],[(1,b'abc',b'other'),(2,b'def',b'new')],[(2,b'def',b'new'),(1,b'abc',b'original')]):
            bad,br=archive(rows)
            with self.assertRaises(ValueError):preserve(old,orows,bad,br)


if __name__=='__main__':unittest.main()
