import struct
import unittest
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import xbox_texture_to_dds as x

def trailer(fmt,w,h,standalone=False):
    pitch=x.storage(w,h,8 if fmt==18 else 16)[2]
    return struct.pack(">13I",3,1,0,0,0,0xffff0000,0xffff0000,
        0x80000002|((pitch//8)<<22),fmt,(w-1)|((h-1)<<13),0xd10,0,0xa00 if standalone else 0)

class XboxTextureTest(unittest.TestCase):
    def test_tile_bijection(self):
        for bpb in (8,16):
            offsets={x.tiled_offset(i,j,64,bpb) for j in range(64) for i in range(64)}
            self.assertEqual(offsets,set(range(0,64*64*bpb,bpb)))
        self.assertEqual(x.tiled_offset(1,0,32,8),8)
        self.assertEqual(x.tiled_offset(0,1,32,8),16)
    def test_standalone(self):
        name=b"test_texture"
        bpb=8
        payload=bytearray(x.storage(8,8,bpb)[3])
        blocks=[bytes([i])*8 for i in range(1,5)]
        for i,block in enumerate(blocks):
            at=x.tiled_offset(i%2,i//2,32,bpb)
            payload[at:at+8]=block
        header=bytearray(22)
        struct.pack_into(">I",header,1,8)
        struct.pack_into(">I",header,5,8)
        struct.pack_into(">I",header,13,1)
        struct.pack_into(">I",header,17,len(payload))
        data=bytes(payload)+trailer(18,8,8,True)
        raw=b"LFXT"+name+b"\0"+header+struct.pack(">II",len(data)+4,len(data))+data
        _,dds=x.decode(raw,x.resource_hash(name))
        self.assertEqual(dds[:4],b"DDS ")
        self.assertEqual(dds[84:88],b"DXT1")
        self.assertEqual(dds[128:],b"".join(blocks))
        with self.assertRaises(ValueError):x.decode(raw,x.resource_hash(name)+1)
        with self.assertRaises(ValueError):x.decode(raw[:-1],x.resource_hash(name))
    def test_stream(self):
        name=b"test_stream"
        sk=x.resource_hash(name+b"_STREAM")
        header=bytearray(51)
        struct.pack_into(">I",header,1,8)
        struct.pack_into(">I",header,5,8)
        struct.pack_into(">f",header,9,8.)
        struct.pack_into(">I",header,34,sk)
        header[42]=1
        struct.pack_into(">If",header,43,16384,16.)
        resident=b"\x11"*16384+trailer(20,8,8)
        raw=b"LFXT"+name+b"\0"+header+struct.pack(">II",len(resident)+4,len(resident))+resident
        st=b"\x22"*16384+trailer(20,16,16)
        st=struct.pack(">I",len(st))+st
        _,dds=x.decode(raw,x.resource_hash(name),st,sk)
        self.assertEqual(dds[84:88],b"DXT5")
        self.assertEqual(dds[128:],b"\x22"*256+b"\x11"*64)
        with self.assertRaises(ValueError):x.decode(raw,x.resource_hash(name),st,sk+1)
        with self.assertRaises(ValueError):x.decode(raw,x.resource_hash(name),st[:-1],sk)
        _,resident_dds=x.decode(raw,x.resource_hash(name),None,sk,resident_only=True)
        self.assertEqual(resident_dds[128:],b"\x11"*64)
        self.assertEqual(struct.unpack_from("<II",resident_dds,12),(8,8))
        with self.assertRaises(ValueError):x.decode(raw,x.resource_hash(name),None,sk+1,resident_only=True)
        with self.assertRaises(ValueError):x.decode(raw,x.resource_hash(name),st,sk,resident_only=True)
        with self.assertRaises(ValueError):x.decode(raw,x.resource_hash(name))
        bad=bytearray(raw);struct.pack_into(">I",bad,4+len(name)+1+43,16385)
        with self.assertRaises(ValueError):x.decode(bytes(bad),x.resource_hash(name),None,sk,resident_only=True)
        # Same stream layout, but explicit-alpha BC2 must produce DXT3.
        bc2=raw[:-52]+trailer(19,8,8)
        bc2stream=st[:-52]+trailer(19,16,16)
        _,bc2dds=x.decode(bc2,x.resource_hash(name),bc2stream,sk)
        self.assertEqual(bc2dds[84:88],b"DXT3")
        self.assertEqual(bc2dds[128:],dds[128:])

if __name__=="__main__":
    unittest.main()
