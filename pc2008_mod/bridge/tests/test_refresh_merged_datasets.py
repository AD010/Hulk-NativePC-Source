"""Synthetic regressions for direct-Data embedded graphics synchronization."""
from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from refresh_merged_datasets import refresh_record
from pc_dataset_codec import encode_pc, decode


class EmbeddedGraphicsRefresh(unittest.TestCase):
    def setUp(self):
        self.name=b'fixture'
        self.key=zlib.crc32(self.name.upper())
        self.before={'Models':{1:(4,3,0)},'ShaderEffects':{2:(4,4,0)},'Datasets':{}}
        self.after={'Models':{1:(4,5,0)},'ShaderEffects':{2:(4,4,0)},'Datasets':{}}
        self.sources={'Models':(b'headold',b'headmodel'),
                      'ShaderEffects':(b'headabcd',b'headABCD')}

    def payload(self, model=b'old', effect=b'abcd'):
        return encode_pc(self.name,[(b'Models','Models',[(1,model)]),
                                    (b'ShaderEffects','ShaderEffects',[(2,effect)])])

    def test_changed_size_and_same_size(self):
        result, counts, nested = refresh_record(self.payload(),self.key,self.before,
                                                self.after,self.sources)
        self.assertEqual(result,self.payload(b'model',b'ABCD'))
        self.assertEqual(counts,{'Models':1,'ShaderEffects':1})
        self.assertFalse(nested)
        self.assertEqual(decode(result,'<',self.after,self.key)[0],self.name)

    def test_conflicting_embedded_copy_rejected(self):
        with self.assertRaises(ValueError):
            refresh_record(self.payload(b'bad'),self.key,self.before,self.after,self.sources)

    def test_no_witness_rejected(self):
        with self.assertRaises(ValueError):
            refresh_record(self.payload(),self.key,self.before,self.after,{})

    def test_unchanged_record_preserved(self):
        raw=self.payload()
        sources={'Models':(b'headold',b'headold'),'ShaderEffects':(b'headabcd',b'headabcd')}
        result,counts,nested=refresh_record(raw,self.key,self.before,self.before,sources)
        self.assertEqual(result,raw)
        self.assertFalse(counts)
        self.assertFalse(nested)


if __name__=='__main__':
    unittest.main()
