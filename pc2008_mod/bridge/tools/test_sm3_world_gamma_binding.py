"""Unit tests of specialized binding admission, not FXC or GPU validation."""
import unittest
from unittest.mock import patch
from types import SimpleNamespace
import sys

import compile_sm3_world_gamma_bank as gamma


class SpecializedBindings(unittest.TestCase):
    def setUp(self):
        self.row=dict(effect=1,ordinal=0,stage=2,mask=4,source_sha256='a'*64)
        self.reflection={'stage':2}
        self.info=dict(source='a'*64,profile='ps_3_0',variant='alpha0',native_reflection=self.reflection)
        self.recipe=dict(operations=[dict(kind='material_texture',source_slot=2,register=0)],unresolved=[])
        self.base=dict(bytecode_sha256='b'*64,reflection={'stage':1})
        self.link={'declaration_linkage':True}
        self.modules=patch.dict(sys.modules,{'sm3_native_reflection':SimpleNamespace(
            reflect=lambda data,stage:self.reflection,pair_linkage=lambda vs,ps:self.link),
            'sm3_binding_recipes':SimpleNamespace(recipe=lambda row,refl:self.recipe)})
        self.modules.start();self.addCleanup(self.modules.stop)
    def call(self,base=None):
        return gamma.variant_bindings(self.row,self.info,b'test only',base)
    def test_specialization_physical_register_differs_from_source(self):
        a=self.call(self.base)
        self.assertEqual(a['source_sampler_mask'],4)
        self.assertEqual(a['binding_recipe']['operations'][0]['register'],0)
        self.assertTrue(a['declaration_linkage']['declaration_linkage'])
        self.assertFalse(a['runtime_verified'])
    def test_without_base(self):
        self.assertIsNone(self.call()['declaration_linkage'])
    def test_mask_not_physical_register(self):
        self.row['mask']=1
        with self.assertRaises(ValueError):self.call()
    def test_unknown_binding(self):
        self.recipe['unresolved']=[{}]
        with self.assertRaises(ValueError):self.call()
    def test_bad_identity(self):
        self.info['source']='b'*64
        with self.assertRaises(ValueError):self.call()
    def test_reflection_drift(self):
        self.info['native_reflection']={}
        with self.assertRaises(ValueError):self.call()
    def test_invalid_sampler(self):
        self.recipe['operations'][0]['source_slot']=16
        with self.assertRaises(ValueError):self.call()
    def test_bad_linkage(self):
        self.link['declaration_linkage']=False
        with self.assertRaises(ValueError):self.call(self.base)

if __name__=='__main__':unittest.main()
