import pathlib
import struct
import sys
import unittest
import zlib
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from audit_model_material_layout import surfaces, pc_classes, xbox_effect_candidates, material_candidate


def fixture(order, name=b'fixture', nt=1):
    model=b'model'; key=zlib.crc32(model.upper())
    texture=0x12345678
    block=(struct.pack('>III',5,7,nt)+struct.pack('>'+str(nt)+'I',*([texture]*nt))+b'\x00'*20
           if order=='>' else struct.pack('<I',nt)+struct.pack('<'+str(nt)+'I',*([texture]*nt))+b'\x00'*53)
    prefix=(b'\x00\x01' if order=='>' else b'\x01\x00')+b'\x00'*4+model+b'\x00\x00'+struct.pack(order+'I',1)
    header=struct.pack(order+'11I',0,0,0xffffffff,0,0,1,0,0,len(block),1,2)
    return key,prefix+name+b'\x00'+header+block,{texture:(4,8,0)}


class MaterialLayout(unittest.TestCase):
    def test_sequential_pc_and_long_xbox_name(self):
        for order,name in (('<',b'fixture'),('>',b'a'*244)):
            key,raw,tex=fixture(order,name)
            _,end,rows=surfaces(raw+b'opaque geometry',key,order,tex)
            self.assertEqual(end,len(raw))
            self.assertEqual(rows[0]['texture_ids'],[0x12345678])
            self.assertEqual(rows[0]['name'],name.decode())
            self.assertEqual(rows[0]['class_crc32'],2)

    def test_truncation_and_unknown_texture(self):
        for order in ('<','>'):
            key,raw,tex=fixture(order)
            with self.assertRaises(ValueError):surfaces(raw[:-1],key,order,tex)
            with self.assertRaises(ValueError):surfaces(raw,key,order,{})

    def test_invalid_texture_count(self):
        for order,nt in (('<',3),('>',8)):
            key,raw,tex=fixture(order,nt=nt)
            with self.assertRaises(ValueError):surfaces(raw,key,order,tex)

    def test_source_material_index_bounds(self):
        rows=[{'ordinal':0},{'ordinal':1}]
        raw=b'head'+b'\x01'+struct.pack('>I',1)
        self.assertIs(material_candidate(raw,4,4,rows),rows[1])
        for offset,start,data in ((4,5,raw),(4,4,raw[:-1]),
                                  (4,4,b'head'+b'\x00'+struct.pack('>I',2))):
            with self.assertRaises(ValueError):material_candidate(data,offset,start,rows)

    def test_exact_case_class_crc(self):
        name=b'ELastGenRigidShader';key=zlib.crc32(name)
        self.assertEqual(pc_classes(name+b'\x00')[key],{name.decode()})
        self.assertNotEqual(key,zlib.crc32(name.upper()))

    def test_effect_candidate_not_resource_crc(self):
        name=b'Metal';key=zlib.crc32(name.upper());arc=b'head'+name+b'\x00'
        match=xbox_effect_candidates(arc,{key:(4,len(name)+1,0)})
        self.assertEqual(match[zlib.crc32(b'EMetalShader')],{(key,'Metal','EMetalShader')})
        self.assertNotIn(key,match)


if __name__=='__main__':unittest.main()
