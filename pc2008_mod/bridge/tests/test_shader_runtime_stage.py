import json,struct,sys,tempfile,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_pc_shader_candidates import stage_runtime_candidates,sha
from port_xenos_ps import normalize

def shader(reg=3,opcode=1,version=0xffff0200):
    table=bytearray(100)
    struct.pack_into('<7I',table,0,28,76,version,1,28,0,80)
    struct.pack_into('<I4H2I',table,28,64,2,reg,1,0,48,0)
    struct.pack_into('<6HI',table,48,1,3,1,4,1,0,0)
    table[64:69]=b'Tint\0';table[76:80]=b'fxc\0';table[80:87]=b'ps_2_0\0'
    return struct.pack('<II4s',version,((len(table)//4+1)<<16)|65534,b'CTAB')+table+struct.pack('<4I',0x02000000|opcode,0x800f0000,0xa0e40003,65535)

class RuntimeShaderStage(unittest.TestCase):
    def test_atomic_stage_and_exact_identity(self):
        with tempfile.TemporaryDirectory() as folder:
            out=Path(folder)/'candidate'
            original=shader();new=normalize(original,shader(opcode=2))
            rows=stage_runtime_candidates(out,['A'],{'A':(original,new)})
            path=out/'HulkBridge'/'shaders'/('PS_'+sha(original)+'.bin')
            self.assertEqual(path.read_bytes(),new)
            report=json.loads((out/'runtime_candidate.json').read_text())
            self.assertEqual(report['files'],rows)
            self.assertEqual(rows[0]['sha256'],sha(new))
            self.assertFalse(report['live_game_verified'])
            with self.assertRaises(ValueError):stage_runtime_candidates(out,['A'],{'A':(original,new)})
    def test_refuse_partial_conflicting_and_wrong_profile(self):
        with tempfile.TemporaryDirectory() as folder:
            out=Path(folder)/'candidate'
            original=shader();new=shader(opcode=2)
            for selected,compiled in (
                (['A','B'],{'A':(original,new)}),
                (['A'],{'A':(original,original)}),
                (['A'],{'A':(original,shader(reg=4,opcode=2))}),
                (['A'],{'A':(original,shader(opcode=2,version=0xffff0300))}),
                (['A','B'],{'A':(original,new),'B':(original,shader(opcode=3))})):
                with self.assertRaises(ValueError):stage_runtime_candidates(out,selected,compiled)
                self.assertFalse(out.exists())
if __name__=='__main__':unittest.main()
