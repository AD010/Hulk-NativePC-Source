"""Full original private PC/Xbox ShaderEffect tail roundtrip regression."""
import os
import json
from pathlib import Path
import sys
import unittest
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_effect_tail_layout import decode_tail,encode_tail,convert_tail
from sm3_effect_pass_catalog import catalog
from build_hulk_pc_bridge import parse_index


@unittest.skipUnless(all(os.environ.get(k) for k in (
    'HULK_SM3_SOURCE_BANK','HULK_PC_ORIGINAL_INDEX','HULK_PC_ORIGINAL_SHADEREF')),
    'owner original corpora required')
class OriginalEffectTails(unittest.TestCase):
    def test_all_original_tails(self):
        index=Path(os.environ['HULK_PC_ORIGINAL_INDEX']).read_bytes()
        arc=Path(os.environ['HULK_PC_ORIGINAL_SHADEREF']).read_bytes()
        with zipfile.ZipFile(os.environ['HULK_SM3_SOURCE_BANK']) as z:
            report=catalog(z,index,arc)
            m=json.loads(z.read('manifest.json'))
            rows=dict(parse_index(index))['ShaderEffects']
            data=[('>',report['xbox'][r['hash']],z.read(r['private_file'])) for r in m['records']]
            data.extend(('<',report['pc'][key],arc[off:off+size]) for key,(off,size,_) in rows.items())
            counts={'<':[0,0,0],'>':[0,0,0]}
            for endian,effect,raw in data:
                h=bytes.fromhex(effect['header_raw']);tail=raw[effect['tail_offset']:]
                tree=decode_tail(tail,h,endian)
                self.assertEqual(encode_tail(tree,h,endian),tail)
                other='>' if endian=='<' else '<'
                h2,t2=convert_tail(tail,h,endian,other)
                self.assertEqual(convert_tail(t2,h2,other,endian),(h,tail))
                counts[endian][0]+=1
                counts[endian][1]+=len(tail)
                counts[endian][2]+=sum(len(g[1]) for g in tree['parameter_groups'])
                for bad in (tail[:-1],tail+b'\0'):
                    with self.assertRaises(ValueError):decode_tail(bad,h,endian)
            self.assertEqual(counts,{'<':[36,30544,2013],'>':[233,544776,15013]})


if __name__=='__main__':unittest.main()
