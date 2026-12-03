import os
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import xbox_texture_to_dds as codec
import build_texture_cache as cache
import stage_pc_full_bc_textures as stage


class FullBcTxfl(unittest.TestCase):
    def test_explicit_mip_sizes_and_kind(self):
        for fmt,bpb in ((18,8),(19,16),(20,16)):
            w,h=16,8
            mips=[bytes([i+1])*(((max(1,w>>i)+3)//4)*((max(1,h>>i)+3)//4)*bpb)
                  for i in range(5)]
            dds=codec.make_dds(w,h,fmt,mips)
            name=b'original_texture'
            key=codec.resource_hash(name)
            for kind in (0,1):
                raw=stage.envelope(name,kind,dds)
                base=5+len(name)
                self.assertEqual(struct.unpack_from('<B2IfI',raw,base),(kind,16,8,struct.unpack('<f',struct.pack('<f',128**.5))[0],5))
                self.assertEqual(struct.unpack_from('<5I',raw,base+17),tuple(map(len,mips)))
                self.assertEqual(stage.original_template(raw,key),(name,kind,dds))
                corrupt=bytearray(raw);corrupt[base+17]^=1
                with self.assertRaises(ValueError):stage.original_template(bytes(corrupt),key)
                with self.assertRaises(ValueError):stage.envelope(name,kind,dds[:-1])
            with self.assertRaises(ValueError):stage.envelope(name,2,dds)
            with self.assertRaises(ValueError):stage.envelope(b'bad/name',1,dds)

    @unittest.skipUnless(all(os.environ.get(k) for k in (
        'HULK_PC_ORIGINAL_INDEX','HULK_PC_ORIGINAL_TEXTURES')),
        'owner-supplied original texture archive required')
    def test_original_corpus_roundtrip(self):
        index=Path(os.environ['HULK_PC_ORIGINAL_INDEX'])
        arc=Path(os.environ['HULK_PC_ORIGINAL_TEXTURES'])
        self.assertEqual(stage.sha(index.read_bytes()),stage.PINS['pc_index'])
        rows=cache.pc_textures(index)
        with codec.ArchiveReader(arc,rows) as reader:
            stage.check_source(reader,stage.PINS['pc_arc'])
            n=0
            for k in rows:
                try:stage.original_template(reader.read(k),k)
                except (ValueError,struct.error,UnicodeError):continue
                n+=1
        self.assertEqual(n,1176)


if __name__=='__main__':unittest.main()
