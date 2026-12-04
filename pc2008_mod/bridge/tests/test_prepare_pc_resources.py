import struct,sys,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import prepare_pc_resources as p
import build_hulk_pc_bridge as w
import xbox_texture_to_dds as x

def archive(path,items):
    raw=bytearray(b'\0'*4);rows={}
    for name,dds in items:
        key=x.resource_hash(name.encode())
        payload=b'TXFL'+name.encode()+b'\0'+b'\x11'*40+dds
        rows[key]=(len(raw),len(payload),0);raw.extend(payload)
    struct.pack_into('<I',raw,0,len(raw))
    path.write_bytes(raw)
    return rows

class UnifiedResources(unittest.TestCase):
    def test_preview_routes_requested_mip_decoder_to_cache(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);index=root/'index.ind';index.write_bytes(b'')
            data=root/'Data';data.mkdir()
            for complete in (True,False):
                with self.subTest(complete=complete), \
                     patch.object(p.source_identity,'snapshot',return_value=[]), \
                     patch.object(p.world,'parse_index',return_value=[('Textures',{})]), \
                     patch.object(p.cache,'build',side_effect=RuntimeError('cache dispatch')) as build:
                    with self.assertRaisesRegex(RuntimeError,'cache dispatch'):
                        p.prepare(index,data,index,root/'TEXTURES.ARC','usa',root/'preview',
                                  complete_mips=complete)
                    self.assertIs(build.call_args.kwargs['complete_mips'],complete)
                    self.assertFalse((root/'preview').exists())

    def test_cli_selects_complete_mips_unless_legacy_is_explicit(self):
        args=['prepare_pc_resources.py','--pc-index','index.ind','--pc-data','Data',
              '--xb-index','INDEX.IND','--xb-arc','TEXTURES.ARC','--out','preview','--region','usa']
        report=dict(decoded_texture_candidates=0,converted_txfl_records=0,
                    runtime_dds_files=0,runtime_shader_candidates=[],live_game_verified=False)
        for extra,complete in (([],True),(['--legacy-mip-decoder'],False)):
            with self.subTest(complete=complete),patch.object(sys,'argv',args+extra), \
                 patch.object(p,'prepare',return_value=report) as prepare,patch('builtins.print'):
                p.main()
                self.assertIs(prepare.call_args.kwargs['complete_mips'],complete)

    def test_loose_without_exact_txfl_mip_and_cross_generation_collision(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);old=root/'old.arc';final=root/'new.arc'
            a=x.make_dds(6,6,18,[b'\x01'*32])
            b=x.make_dds(6,6,18,[b'\x02'*32])
            hd=x.make_dds(9,9,18,[b'\x03'*72])
            rows=archive(old,[('wall',a),('other',b)])
            digest=w.hash256(a)
            d=root/'decoded';d.mkdir();(d/(digest+'.dds')).write_bytes(hd)
            report={'include_same_resolution':False,'replacements':[
                {'resource_hash':f'{x.resource_hash(b"wall"):08x}','name':'wall',
                 'pc_dds_sha256':digest,'xbox_dds_sha256':w.hash256(hd)}]}
            out=root/'textures'
            r=p.stage_remaining_dds(old,rows,old,rows,d,report,out)
            self.assertEqual(r['added'],1)
            self.assertEqual((out/(digest+'.dds')).read_bytes(),hd)
            self.assertEqual(p.stage_remaining_dds(old,rows,old,rows,d,report,out)['reused'],1)
            # Other texture becomes byte-identical to original wall in the sidecar.
            final_rows=archive(final,[('wall',b),('other',a)])
            r=p.stage_remaining_dds(old,rows,final,final_rows,d,report,root/'blocked')
            self.assertEqual(r['added'],0)
            self.assertEqual(len(r['skipped']),1)
            self.assertFalse((root/'blocked').exists())
            (d/(digest+'.dds')).write_bytes(a)
            with self.assertRaises(ValueError):
                p.stage_remaining_dds(old,rows,old,rows,d,report,root/'bad')
    def test_sign_uv_requires_changed_paired_resident_and_exact_hd_source(self):
        import stage_pc_sign_uv as sign
        row={'resource_hash':sign.TEXTURE,'resident_changed':True,
             'runtime_dds_path':'sign.dds','runtime_dds_sha256':'a'*64}
        manifest={'groups':{'Textures':[row]}}
        report={'replacements':[{'resource_hash':f'{sign.TEXTURE:08x}',
                 'source_mips':'stream_and_resident','xbox_dds_sha256':'a'*64}]}
        self.assertIs(sign.paired_texture_row(manifest,report),row)
        row['resident_changed']=False
        with self.assertRaisesRegex(ValueError,'changed paired TXFL'):
            sign.paired_texture_row(manifest,report)
        row['resident_changed']=True
        row['runtime_dds_sha256']='b'*64
        with self.assertRaisesRegex(ValueError,'source identity mismatch'):
            sign.paired_texture_row(manifest,report)
        row['runtime_dds_sha256']='a'*64
        report['replacements'][0]['source_mips']='resident_only'
        with self.assertRaises(ValueError):
            sign.paired_texture_row(manifest,report)
        report['replacements'][0]['source_mips']='stream_and_resident'
        manifest['groups']['Textures'].append(dict(row))
        with self.assertRaises(ValueError):
            sign.paired_texture_row(manifest,report)

if __name__=='__main__':unittest.main()
