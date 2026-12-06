import struct, unittest, zlib
from test_pc_animation_codec import fixture, KEY, NAME
from pc_animation_codec_extended import convert, UnsupportedEventGraph
from pc_animation_event_graph import graph, authenticate

def make(order,rows=None,ref=2,root=0,marker=0xb7):
    pack=lambda f,*a:struct.pack(order+f,*a)
    if rows is None: rows=[(0xf76b628f,0,0),(0x059bdd64,0,0),(0x69eaaab1,1,1),(0xbc85ff41,0,1),(0x5f330d35,0,1),(0xdaff33de,0,1)]
    header=b''.join(pack('IHI',*r) for r in rows)
    script=pack('I',0x10203040)+b'handler\0'+pack('4I',3,ref,3,0)+pack('3I',2,0x01020304,0xfedcba98)+bytes([marker])
    symbol=pack('I',0x98abcdef)+b'symbol\0\xb7'
    boolean=b'\x01\xb7'
    particle=pack('4I',0x11223344,0x55667788,0x99aabbcc,0xddeeff00)+b'\xb7'
    return fixture(order,(0,),4)+header+script+symbol+boolean+particle+pack('I',root)

def cv(v,k=KEY,e='>',t='<',name=None):return convert(v,k,e,t,name,graph_reader=graph)

class EventGraphs(unittest.TestCase):
    def test_full_known_graph(self):
        for e,t in [('>','<'),('<','>')]:
            original=make(e);out,info=cv(original,e=e,t=t)
            self.assertEqual(out,make(t));self.assertEqual(cv(out,e=t,t=e)[0],original)
            self.assertEqual((info['graph_objects'],info['graph_refs']),(4,3))
    def test_multiple_events(self):
        base=fixture('>',(0,),4);tail=make('>')[len(base):];at=len(base)-84-4
        # events field immediately precedes 80-byte event plus 4-byte count.
        src=base[:at]+struct.pack('>I',2)+base[at+4:]+tail+base[at+4:]+tail
        out,info=cv(src);self.assertEqual(cv(out,e='<',t='>')[0],src);self.assertEqual(info['graph_objects'],8)
    def test_truncation(self):
        data=make('>')
        for n in range(len(data)):
            with self.assertRaises(ValueError):cv(data[:n])
    def test_bad_references(self):
        for r in (5,0xffffffff):
            with self.assertRaises(ValueError):cv(make('>',ref=r))
    def test_bad_root(self):
        for r in (4,0xffffffff):
            with self.assertRaises(ValueError):cv(make('>',root=r))
    def test_bad_marker(self):
        with self.assertRaises(ValueError):cv(make('>',marker=0))
    def test_invalid_class_version_count_duplicate(self):
        for rows in ([(0x69eaaab1,0,4)],[(0xf76b628f,0,1)],[(0xdaff33de,0,5)],[(0xf76b628f,0,0),(0xf76b628f,0,0)]):
            with self.assertRaises(ValueError):cv(make('>',rows=rows))
    def test_unknown_class(self):
        with self.assertRaises(UnsupportedEventGraph):cv(make('>',rows=[(0x12345678,0,4)]))
    def test_alias_inverse(self):
        name=b'hulkpc_xbanim_01234567';a=make('>');b,_=cv(a,name=name)
        self.assertEqual(cv(b,zlib.crc32(name.upper()),'<','>',NAME)[0],a)
    def test_old_default_rejects(self):
        with self.assertRaises(UnsupportedEventGraph):convert(make('>'),KEY,'>','<')
    def test_image(self):self.assertFalse(authenticate(b''))

if __name__=='__main__':unittest.main()
