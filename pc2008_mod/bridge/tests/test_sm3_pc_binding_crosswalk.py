"""Regression against exact owner-supplied PC and Xbox effect data."""
import os
from pathlib import Path
import sys
import unittest
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_pc_binding_crosswalk import build, compare, pc_bindings


class BindingCrosswalk(unittest.TestCase):
    def test_shape_and_register_translation(self):
        pc={'name':'Matrix','register_set':2,'register':3,'registers':4,
            'parameter_class':3,'parameter_type':3,'rows':4,'columns':4,'elements':1}
        xbox=dict(pc,register=21)
        r=compare([pc],[xbox])
        self.assertEqual(r['matched'][0]['pc_register'],3)
        self.assertEqual(r['matched'][0]['xbox_register'],21)
        self.assertFalse(r['conflicts'])
        self.assertFalse(compare([pc],[dict(xbox,rows=3)])['matched'])
        self.assertEqual(len(compare([pc],[dict(xbox,rows=3)])['conflicts']),1)
        self.assertEqual(compare([pc],[])['pc_only'],[pc])
        with self.assertRaises(ValueError):compare([pc,pc],[xbox])
        with self.assertRaises(ValueError):pc_bindings(b'\0'*12,'PS')

    @unittest.skipUnless(all(os.environ.get(k) for k in (
        'HULK_SM3_SOURCE_BANK','HULK_PC_ORIGINAL_INDEX','HULK_PC_ORIGINAL_SHADEREF')),
        'private original EoR archives required')
    def test_original_full_binding_inventory(self):
        with zipfile.ZipFile(os.environ['HULK_SM3_SOURCE_BANK']) as z:
            r=build(z,Path(os.environ['HULK_PC_ORIGINAL_INDEX']).read_bytes(),
                    Path(os.environ['HULK_PC_ORIGINAL_SHADEREF']).read_bytes())
        self.assertEqual(len(r['pc_programs']),46)
        self.assertEqual(len(r['pc_occurrences']),196)
        self.assertEqual(len(r['source_stage_maps']),16)
        self.assertEqual(r['totals'],{'matched':24,'conflicts':0,'pc_only':9,'xbox_only':4})
        self.assertFalse(r['compiled_register_mapping_verified'])
        self.assertFalse(r['runtime_verified'])


if __name__=='__main__':unittest.main()
