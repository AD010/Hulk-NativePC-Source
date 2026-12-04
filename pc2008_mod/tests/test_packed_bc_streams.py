"""Distinguish four packed resident levels from two physical allocations."""
from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
from packed_bc_streams import decode
from xbox_texture_to_dds import decode_complete
from build_texture_cache import match
from stage_pc_packed_stream_textures import dds_layout, native, special_layout


def tile(x,y):
    # Scalar BC3 offset for one 32x32-block allocation.
    v=((y//2)%8*8+x%8)*16
    return ((v//256)*4096+((v//32)%8)*256+((v//16)%2)*32+
            (v%16)+((y//16)%2)*2048+((x//8)%4^((y//8)%2)*2)*64+(y%2)*16)


def fixture():
    name=b'packed_stream_fixture';key=zlib.crc32(name.upper());sk=zlib.crc32(name.upper()+b'_STREAM')
    alloc=16384;top=bytearray(alloc);base=bytearray(alloc);tail=bytearray(alloc);levels=[]
    for i,(dest,blocks,px) in enumerate(((top,16,0),(base,8,0),(tail,4,4),(tail,2,2),(tail,1,1))):
        linear=bytearray()
        for y in range(blocks):
            for x in range(blocks):
                value=struct.pack('<4I',i,x,y,0x12345678)
                at=tile(x+px,y);dest[at:at+16]=value;linear.extend(value)
        levels.append(bytes(linear))
    def desc(w,mips,mip_addr):
        return struct.pack('>13I',3,1,0,0,0,0xffff0000,0xffff0000,0x810000fe,20,(w-1)|((w-1)<<13),0xd10,(mips-1)<<6,mip_addr|0xa00)
    data=bytes(base+tail)+desc(32,4,0x4000)
    meta=struct.pack('>B2IfI4iB2IBIf',1,32,32,32.,4,alloc,-32,-16,1008,1,sk,0,1,alloc,64.)
    raw=b'LFXT'+name+b'\0'+meta+struct.pack('>2I',len(data)+4,len(data))+data
    stream=struct.pack('>I',alloc+52)+top+desc(64,1,0)
    return raw,key,stream,sk,levels


class PackedBCStreams(unittest.TestCase):
    def test_full_chain_has_all_five_levels(self):
        raw,key,stream,sk,levels=fixture();name,dds=decode(raw,key,stream,sk)
        self.assertEqual(dds_layout(dds)[:3],(64,64,5))
        self.assertEqual(dds[128:],b''.join(levels))
        self.assertEqual(native(name,1,dds)[-len(dds):],dds)

    def test_resident_preview_has_all_four_levels(self):
        raw,key,stream,sk,levels=fixture();_,dds=decode(raw,key,stream_key=sk,resident_only=True)
        self.assertEqual(dds_layout(dds)[:3],(32,32,4));self.assertEqual(dds[128:],b''.join(levels[1:]))

    def test_missing_stream_or_mismatched_owner_is_rejected(self):
        raw,key,stream,sk,_=fixture()
        for args,kwargs in (((raw,key),{}),((raw,key,stream,sk^1),{}),((raw,key,stream[:-1],sk),{}),
                            ((raw,key,stream,sk),{'resident_only':True})):
            with self.assertRaises(ValueError):decode(*args,**kwargs)

    def test_reject_corrupt_stream_mip_count(self):
        raw,key,stream,sk,_=fixture();bad=bytearray(stream);struct.pack_into('>I',bad,len(bad)-8,64)
        with self.assertRaises(ValueError):decode(raw,key,bad,sk)

    def test_special_layout_preserves_all_levels_and_format(self):
        name=b'special_fixture';w,h,n=4,4,3
        for fmt,bpp,pixel in ((6,4,[32,65,0,32,0xff0000,0xff00,0xff,0xff000000]),
                              (29,8,[32,4,113,0,0,0,0,0])):
            sizes=[16*bpp,4*bpp,bpp]
            dds=b'DDS '+struct.pack('<31I',*([124,0x2100f,h,w,w*bpp,0,n]+[0]*11+pixel+[0x401008,0,0,0,0]))+bytes(sum(sizes))
            txfl=b'TXFL'+name+b'\0'+struct.pack('<B2IfI3IBI',1,w,h,4.,n,*sizes,0,len(dds))+dds
            self.assertEqual(special_layout(txfl,name,fmt),(w,h,n,dds))
            with self.assertRaises(ValueError):special_layout(txfl[:-1],name,fmt)
            with self.assertRaises(ValueError):special_layout(txfl,name,29 if fmt==6 else 6)

    def test_complete_dispatch_and_cache_use_all_authored_levels(self):
        raw,key,stream,sk,levels=fixture()
        name,full=decode_complete(raw,key,stream,sk)
        _,resident=decode_complete(raw,key,stream_key=sk,resident_only=True)
        self.assertEqual(full[128:],b''.join(levels))
        self.assertEqual(resident[128:],b''.join(levels[1:]))
        _,data,metadata=match(native(name,1,resident),key,raw,stream,sk,complete_mips=True)
        self.assertEqual(data,full)
        self.assertEqual(metadata['xbox'],[64,64,5])
        self.assertEqual(metadata['pc'],[32,32,4])

    def test_complete_dispatch_never_falls_back_to_incomplete_chain(self):
        raw,key,stream,sk,_=fixture()
        for args in ((raw,key),(raw,key,stream[:-1],sk),(raw,key,stream,sk^1)):
            with self.assertRaises(ValueError):decode_complete(*args)


if __name__=='__main__':unittest.main()
