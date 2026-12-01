import json,struct,sys,tempfile,unittest
from unittest.mock import patch
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from build_pc_shader_candidates import stage_runtime_candidates,sha
from port_xenos_ps import normalize
import prepare_pc_resources as prepare
import build_pc_shader_candidates as candidates
import build_hulk_pc_bridge as world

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
    def test_join_world_shader_ownership_and_abi(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            old=shader()
            new=normalize(old,shader(opcode=2))
            key=123
            data=root/'original';data.mkdir()
            arc=data/'SHADEREF.ARC'
            def archive(path,items):
                raw=bytearray(b'\0'*4);rows={}
                for k,payload in items:
                    rows[k]=(len(raw),len(payload),0)
                    raw.extend(payload)
                struct.pack_into('<I',raw,0,len(raw))
                path.write_bytes(raw)
                return rows
            rows=archive(arc,[(key,old)])
            manifest_dir=root/'compiled'
            stage_runtime_candidates(manifest_dir,['A'],{'A':(old,new)})
            manifest=manifest_dir/'runtime_candidate.json'
            pair=(('A',key,sha(old),'unused'),)
            with patch.object(candidates,'PAIRS',pair),patch.object(candidates,'PC_SHA',sha(arc.read_bytes())):
                sidecar=root/'combined';sidecar.mkdir()
                result=prepare.stage_runtime_shaders(manifest,data,{'ShaderEffects':rows},sidecar)
                self.assertEqual(len(result),1)
                name='PS_'+sha(old)+'.bin'
                self.assertEqual((sidecar/'shaders'/name).read_bytes(),new)
                # Changing the selected shader in the world archive prevents
                # the same identity from being globally applied a second time.
                final=root/'changed';(final/'Data').mkdir(parents=True)
                final_rows=archive(final/'Data'/'SHADEREF.ARC',[(key,new)])
                groups=[('ShaderEffects',final_rows)]+[(f'Group{i}',{}) for i in range(25)]
                (final/'Data'/'index.ind').write_bytes(world.pack_index(groups))
                with self.assertRaises(ValueError):
                    prepare.stage_runtime_shaders(manifest,data,{'ShaderEffects':rows},final)
                self.assertFalse((final/'shaders').exists())
                # Keeping the exact PS but changing the enclosing effect
                # (e.g. its VS or pass flags) is not safe ABI evidence.
                final_rows=archive(final/'Data'/'SHADEREF.ARC',[(key,old+b'changed-pass')])
                groups[0]=('ShaderEffects',final_rows)
                (final/'Data'/'index.ind').write_bytes(world.pack_index(groups))
                with self.assertRaises(ValueError):
                    prepare.stage_runtime_shaders(manifest,data,{'ShaderEffects':rows},final)
                self.assertFalse((final/'shaders').exists())
                # A same-profile shader shared by an unrelated effect is also
                # ambiguous, even when the intended owner's bytes are intact.
                final_rows=archive(final/'Data'/'SHADEREF.ARC',[(key,old),(456,old)])
                groups[0]=('ShaderEffects',final_rows)
                (final/'Data'/'index.ind').write_bytes(world.pack_index(groups))
                with self.assertRaises(ValueError):
                    prepare.stage_runtime_shaders(manifest,data,{'ShaderEffects':rows},final)
                # Valid hash alone is not enough: independently reject ABI drift.
                bad=shader(reg=4,opcode=2)
                (manifest_dir/'HulkBridge'/'shaders'/name).write_bytes(bad)
                report=json.loads(manifest.read_text())
                report['files'][0]['sha256']=sha(bad)
                report['files'][0]['bytes']=len(bad)
                manifest.write_text(json.dumps(report))
                wrong=root/'bad';wrong.mkdir()
                with self.assertRaises(ValueError):
                    prepare.stage_runtime_shaders(manifest,data,{'ShaderEffects':rows},wrong)
                self.assertFalse((wrong/'shaders').exists())
if __name__=='__main__':unittest.main()
