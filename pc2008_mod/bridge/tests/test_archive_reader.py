import sys,tempfile,unittest,struct
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from xbox_texture_to_dds import ArchiveReader,read_record
from build_texture_cache import _build_cache

class ArchiveReaderTest(unittest.TestCase):
    def test_read_order_and_failure(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/'test.arc'
            path.write_bytes(struct.pack('<I',10)+b'abcXYZ'+b'footer')
            entries={3:(7,3,0),8:(4,3,0)}
            with ArchiveReader(path,entries) as reader:
                self.assertEqual(reader.keys_in_file_order(),[8,3])
                self.assertEqual(reader.read(3),b'XYZ')
                self.assertEqual(reader.read(8),b'abc')
                with self.assertRaises(ValueError):reader.read(1)
            self.assertIsNone(reader.file)
            self.assertEqual(read_record(path,entries,8),b'abc')
            with self.assertRaises(ValueError):ArchiveReader(path,{3:(4,4,0),8:(7,3,0)})
            with self.assertRaises(ValueError):
                with ArchiveReader(path,{3:(4,3,0)}):pass
            with self.assertRaises(ValueError):ArchiveReader(path,{3:(4,6,1)})
    def test_failed_owner_scan_is_not_ignored(self):
        class Broken:
            def keys_in_file_order(self):return [1,2]
            def read(self,key):
                if key==2:raise OSError('read failed')
                return b'not a DDS'
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(OSError):
                _build_cache({1:(),2:()},{},{},Broken(),None,None,'usa',Path(tmp),
                    partial={},has_samples=False,include_same_resolution=False,
                    include_platform_ui=False)
            self.assertFalse((Path(tmp)/'report.json').exists())
if __name__=='__main__':unittest.main()
