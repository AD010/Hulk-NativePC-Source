import struct,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from d3d9_programs import program_end,scan_programs

def words(*values):return struct.pack('<%dI'%len(values),*values)

def shader(version):
    # CTAB with a literal END-like DWORD inside the comment.
    return words(version,0x0008fffe,0x42415443,28,0xffff,version,0,28,0,0,
                 0x05000051,0xa00f0000,0xffff,0,0,0,0xffff)

class ProgramBoundaries(unittest.TestCase):
    def test_exact_offsets_and_immediates(self):
        ps=shader(0xffff0200);vs=shader(0xfffe0200)
        data=b'abc'+ps+b'xyz1234'+vs+b'zzz'
        self.assertEqual(list(scan_programs(data)),
                         [(3,3+len(ps),0xffff0200),
                          (10+len(ps),10+len(ps)+len(vs),0xfffe0200)])
        self.assertEqual(program_end(ps,0),len(ps))
    def test_malformed_programs(self):
        ps=shader(0xffff0300)
        with self.assertRaises(ValueError):program_end(ps[:-4],0)
        with self.assertRaises(ValueError):program_end(words(0xffff0200,0x7ffffffe,0x42415443,28),0)
        with self.assertRaises(ValueError):program_end(words(0xffff0200,0xffff),0)
        self.assertEqual(list(scan_programs(b'not CTAB or native shader')),[])
    def test_embedded_marker_skipped(self):
        # Extra fake CTAB string inside the outer comment cannot be another program.
        inner=words(0xffff0200,0x0008fffe,0x42415443,28,0,0,0,0,0,0,0xffff)
        outer=words(0xffff0200,((8+len(inner)//4)<<16)|0xfffe,
                    0x42415443,28,0,0,0,0,0,0)+inner+words(0xffff)
        self.assertEqual(list(scan_programs(outer)),[(0,len(outer),0xffff0200)])
if __name__=='__main__':unittest.main()
