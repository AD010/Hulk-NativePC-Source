"""Native collision stream, endian widths and fail-closed graph validation."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from model_collision_codec import HEADER_FMT,HEADER,TRAILER,primitives,validate_tree,convert_block,convert_footer


def fixture(order):
    # One quad: base vertex 1, cumulative signed deltas +2,-1,-2.
    blob=b'\0\0\x21\0\x01\x02\xff\xfe'
    bounds=struct.pack(order+'6f',-0.,0.,0.,1.,1.,1.)
    prefix=bounds*2+bytes(8)+struct.pack(order+'4I',327959,0,0,0)+bytes(4)+struct.pack(order+'H',65535)+bytes(8)+struct.pack(order+'2f',0.,0.)+b'\0\x01'
    assert len(prefix)==96
    body=struct.pack(order+HEADER_FMT,*HEADER)+struct.pack(order+'I',len(blob))+blob
    # Root branch points twice to the shared leaf. A second leaf reaches the
    # same primitive through an indexed offset range instead of a direct one.
    body+=struct.pack(order+'3I',2,0,0)+struct.pack(order+'I8H',1,1,2,1,0,0,0,0,0)
    body+=struct.pack(order+'5I',2,0,1,0,2)+bounds+struct.pack(order+'BI',0xb7,0)
    body+=struct.pack(order+'IB',4,0)+struct.pack(order+'12f',0,0,0,1,0,0,1,1,0,0,1,0)
    body+=struct.pack(order+'6I',1,0,0,0,0,0xffffffff)
    return prefix+body+struct.pack(order+'4I',*TRAILER)


class ModelCollisionCodec(unittest.TestCase):
    def test_cumulative_delta_and_wire_byte_order(self):
        self.assertEqual(primitives(b'\0\0\x21\0\x01\x02\xff\xfe',4),{0:(1,3,2,0)})
        self.assertEqual(primitives(b'\0\0\x1b\0\x01\0\x02\0\x03',4),{0:(1,2,3)})
        for bad in (b'\0\0\x21\0\x01\x02\xff',b'\0\0\x21\0\x01\x03\xff\xfe'):
            with self.assertRaises(ValueError):primitives(bad,4)

    def test_whole_footer_roundtrip_and_preserved_blob(self):
        pc,xb=fixture('<'),fixture('>');converted,c=convert_footer(xb,'>','<')
        self.assertEqual(converted,pc);self.assertEqual(convert_footer(pc,'<','>'),(xb,c))
        self.assertEqual(c,{'blocks':1,'primitive_bytes':8,'primitives':1,'offsets':2,'branches':1,'leaves':2,'vertices':4,'ranges':1})
        stop,block,counts=convert_block(xb,96,'>','<')
        self.assertEqual(block,pc[96:stop]);self.assertEqual(counts,c)

    def test_reject_cycles_unreachable_nodes_and_wrong_offsets(self):
        p={0:(0,1,2)}
        for branches,leaves,offsets in (([(1,0,0,0,0,0,0,0),(1,2,0,0,0,0,0,0)],[(0,1)],[]),
                                       ([(1,0,0,0,0,0,0,0)],[(0,1),(0,1)],[]),
                                       ([],[(1,1)],[]),([],[(0,2)],[(0,)]),([],[(0,1)],[(1,)])):
            with self.assertRaises(ValueError):validate_tree(offsets,branches,leaves,p)

    def test_reject_nonempty_trailer_and_wrong_prefix(self):
        raw=fixture('>')
        for bad in (raw[:-1],raw[:-4]+struct.pack('>I',1),raw[:64]+struct.pack('>I',1025)+raw[68:],raw[:49]+b'\x04'+raw[50:]):
            with self.assertRaises(ValueError):convert_footer(bad,'>','<')


if __name__=='__main__':unittest.main()
