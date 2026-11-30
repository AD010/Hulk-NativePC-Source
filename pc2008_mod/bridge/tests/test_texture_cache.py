import sys,struct,unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import build_texture_cache as c
import xbox_texture_to_dds as x

class CacheTest(unittest.TestCase):
    def test_exact_match_and_quality(self):
        name=b'test'; key=x.resource_hash(name)
        old=x.make_dds(4,4,18,[b'\x01'*8])
        new=x.make_dds(8,8,18,[b'\x02'*32,b'\x03'*8])
        raw=b'TXFL'+name+b'\0'+b'\0'*40+old
        with patch.object(x,'decode',return_value=(name,new)):
            digest,data,meta=c.match(raw,key,b'')
            self.assertEqual(digest,c.sha(old));self.assertEqual(data,new)
            self.assertEqual(meta['xbox'],[8,8,2])
        for replacement in (old,x.make_dds(8,4,18,[b'\0'*16]),x.make_dds(8,8,20,[b'\0'*64])):
            with patch.object(x,'decode',return_value=(name,replacement)):
                with self.assertRaises(ValueError): c.match(raw,key,b'')
        with self.assertRaises(ValueError): c.pc_dds(raw[:-1],key)
        with self.assertRaises(ValueError): c.pc_dds(raw,key+1)
    def test_dds_cube_rejected(self):
        raw=bytearray(x.make_dds(4,4,18,[b'\0'*8]))
        struct.pack_into('<I',raw,112,0x200)
        with self.assertRaises(ValueError):c.dds_info(raw)

if __name__=='__main__': unittest.main()
