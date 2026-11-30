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
    def test_same_resolution_original_art(self):
        name=b'test';key=x.resource_hash(name)
        old=x.make_dds(8,8,18,[b'\x01'*32,b'\x02'*8])
        new=x.make_dds(8,8,18,[b'\x03'*32,b'\x02'*8])
        raw=b'TXFL'+name+b'\0'+b'\0'*40+old
        with patch.object(x,'decode',return_value=(name,new)):
            with self.assertRaises(ValueError):c.match(raw,key,b'')
            digest,data,meta=c.match(raw,key,b'',include_same_resolution=True)
            self.assertEqual((digest,data),(c.sha(old),new))
            self.assertEqual(meta['replacement_kind'],'original_art')
        header_only=bytearray(old);header_only[32]=1
        for replacement in (bytes(header_only),x.make_dds(8,8,18,[b'\x03'*32]),
                            x.make_dds(8,8,20,[b'\x03'*64,b'\x02'*16])):
            with patch.object(x,'decode',return_value=(name,replacement)):
                with self.assertRaises(ValueError):
                    c.match(raw,key,b'',include_same_resolution=True)
    def test_dds_cube_rejected(self):
        raw=bytearray(x.make_dds(4,4,18,[b'\0'*8]))
        struct.pack_into('<I',raw,112,0x200)
        with self.assertRaises(ValueError):c.dds_info(raw)

if __name__=='__main__': unittest.main()
