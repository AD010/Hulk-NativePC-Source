import sys,struct,unittest,tempfile,zipfile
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
    def test_private_stream_samples(self):
        name='building_test';key=x.resource_hash(name.encode()+b'_STREAM')
        size=56;raw=struct.pack('>I',size-4)+bytes(size-4)
        with tempfile.TemporaryDirectory() as folder:
            p=Path(folder)/'samples.zip'
            with zipfile.ZipFile(p,'w') as z:
                z.writestr('manifest.txt',f'{name} hash=0x{key:08X} offset=1234 size={size}\n')
                z.writestr(f'samples/{name}_{key:08X}.bin',raw)
            self.assertEqual(c.sample_streams(p,{key:(1234,size,0)}),{key:raw})
            with self.assertRaises(ValueError):c.sample_streams(p,{key:(1235,size,0)})
    def test_platform_ui(self):
        for name in (b'ui_xbox360_a_da',b'HUD_maptext',b'frontend_lightmap_dir',b'system_ribbon'):
            self.assertTrue(c.is_platform_ui(name))
        self.assertFalse(c.is_platform_ui(b'building_brick41c_grunge_ds'))
    def test_bc2_exact_format(self):
        name=b'test';key=x.resource_hash(name)
        old=x.make_dds(4,4,19,[b'\x01'*16])
        new=x.make_dds(8,8,19,[b'\x02'*64,b'\x03'*16])
        raw=b'TXFL'+name+b'\0'+b'\0'*40+old
        with patch.object(x,'decode',return_value=(name,new)):
            self.assertEqual(c.match(raw,key,b'')[1],new)
        different=x.make_dds(8,8,20,[b'\x02'*64,b'\x03'*16])
        with patch.object(x,'decode',return_value=(name,different)):
            with self.assertRaises(ValueError):c.match(raw,key,b'')
    def test_dds_cube_rejected(self):
        raw=bytearray(x.make_dds(4,4,18,[b'\0'*8]))
        struct.pack_into('<I',raw,112,0x200)
        with self.assertRaises(ValueError):c.dds_info(raw)

if __name__=='__main__': unittest.main()
