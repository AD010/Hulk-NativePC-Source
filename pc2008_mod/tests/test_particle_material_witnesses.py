"""Regression coverage for typed particle material projection and fail-closed admission."""
from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from particle_material_witnesses import inspect, convert


def fixture(order, flags, texture, extra, technique):
    # Single EParticleEffectType graph with one root. Every scalar/reference
    # has the same wire width as the recovered original format.
    name=b'particle_projection_fixture';key=zlib.crc32(name.upper())
    data=bytearray(b'\x01\0\0\0\0\0' if order=='<' else b'\0\x01\0\0\0\0')
    data.extend(name+b'\0')
    def put(fmt,*values):data.extend(struct.pack(order+fmt,*values))
    put('III',0,0,1);put('III',7,1,0);put('I',1)
    put('IHI',zlib.crc32(b'EParticleEffectType'),0,1)
    put('18I',flags,*range(1,18));put('8I',*([0]*8))
    for _ in range(2):put('HHHII',0,0,0,0,0)
    put('I',texture)
    if order=='>':put('3I',*extra)
    put('IIB2I3B',technique,42,1,3,4,5,6,7)
    put('I4IIIB6II5I4B',0,1,2,3,4,0,10,1,5,6,7,8,9,10,0,11,12,13,14,15,1,2,3,4)
    put('BI',0xb7,0);put('6I',1,2,3,4,5,6)
    return key,bytes(data)


class ParticleMaterialProjection(unittest.TestCase):
    def setUp(self):
        self.key,self.xbox=fixture('>',0x20aabbcc,123,(456,789,101),2)
        _,self.pc=fixture('<',0x20800000,123,(),0)
        self.src=(0x20800000,123,(456,789,101),2)
        self.dst=(0x20800000,123,(),0)

    def test_exact_nonmaterial_fields_and_native_projection(self):
        _,x=inspect(self.xbox,self.key,'>');_,p=inspect(self.pc,self.key,'<')
        self.assertEqual(x[0][1],p[0][1])
        output,details=convert(self.xbox,self.key,{self.src:self.dst},{self.dst[0]},{123},set())
        self.assertEqual(output,self.pc)
        self.assertEqual(details,[{'source':self.src,'native':self.dst,'policy':'retail_graph_witness'}])

    def test_reject_unwitnessed_material_and_missing_texture(self):
        for mapping,textures in (({}, {123}),({self.src:self.dst},set())):
            with self.assertRaises(ValueError):convert(self.xbox,self.key,mapping,{self.dst[0]},textures,set())

    def test_reject_truncated_or_wrong_owner(self):
        for key,raw in ((self.key,self.xbox[:-1]),(0,self.xbox)):
            with self.assertRaises(ValueError):inspect(raw,key,'>')

    def test_legacy_zero_extension_policy_is_explicit(self):
        key,raw=fixture('>',0x20aabbcc,123,(0,0,0),0)
        output,details=convert(raw,key,{}, {self.dst[0]},{123},set())
        self.assertEqual(output,self.pc)
        self.assertEqual(details[0]['policy'],'previous_zero_extension_policy')


if __name__=='__main__':unittest.main()
