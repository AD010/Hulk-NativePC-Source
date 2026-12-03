import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_binding_recipes import recipe


def binding(name,reg,rs=2,count=1,cls=0,typ=3,cols=1,elements=1):
    return dict(name=name,register=reg,set=rs,registers=count,**{'class':cls},
                type=typ,rows=1,columns=cols,elements=elements)


class Recipes(unittest.TestCase):
    def test_native_bank_and_sampler(self):
        r=recipe({'host_contract':{}},{'stage':2,'ctab':{'bindings':[
            binding('HulkPixelConstants_HulkPixelFloats',3,count=22,cls=1,cols=4,elements=256),
            binding('SPIRV_Cross_CombinedHulkTextureCube_s1HulkSampler_s1',4,rs=3,cls=4,typ=13),
            binding('HulkSharedConstants_g_AlphaThreshold',27)]}})
        self.assertFalse(r['unresolved'])
        self.assertEqual(r['operations'][0]['source_count'],22)
        self.assertEqual(r['operations'][1]['device_sampler'],4)
        self.assertEqual(r['operations'][1]['source_slot'],1)
        self.assertEqual(r['operations'][2]['kind'],'alpha_threshold')

    def test_flag_and_literal(self):
        row={'host_contract':{'host_scalar_flags':[{'uniform':'HulkSM3_BoolBit16','source':'HulkSharedConstants_g_Booleans','bit':16}],
                              'float_max_bits':'0x7f7fffff'}}
        r=recipe(row,{'stage':2,'ctab':{'bindings':[binding('HulkSM3_BoolBit16',2),binding('HulkSM3_FloatMax',3)]}})
        self.assertEqual(r['operations'][0]['bit'],16)
        self.assertEqual(r['operations'][1]['bits'],0x7f7fffff)
        bad=recipe({'host_contract':{}},{'stage':2,'ctab':{'bindings':[binding('Unknown',1)]}})
        self.assertFalse(bad['operations'])
        self.assertEqual(len(bad['unresolved']),1)

    def test_vertex_texture_and_overlap(self):
        row={'host_contract':{'vertex_constant_texture':{'sampler':3}}}
        b=binding('HulkSM3_VertexConstantTexture',3,rs=3,cls=4,typ=12)
        r=recipe(row,{'stage':1,'ctab':{'bindings':[b]}})
        self.assertEqual(r['operations'][0]['device_sampler'],260)
        self.assertEqual(r['operations'][0]['source_count'],256)
        with self.assertRaises(ValueError):
            recipe(row,{'stage':1,'ctab':{'bindings':[b,b]}})


if __name__=='__main__':unittest.main()
