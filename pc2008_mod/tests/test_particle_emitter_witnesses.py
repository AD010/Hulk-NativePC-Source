"""Reject ambiguous or single-resource material evidence."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from particle_emitter_witnesses import select_repeated


class RepeatedEmitterWitnesses(unittest.TestCase):
    def setUp(self):
        self.src=(0x20800000,123,(456,0,0),1)
        self.dst=(0x20800000,123,(),0)
        self.rows=[{'id':1,'emitter_id':10},{'id':2,'emitter_id':10}]

    def test_repeated_unique_projection(self):
        extra,proof=select_repeated({self.src:{self.dst}},{self.src:self.rows},{})
        self.assertEqual(extra,{self.src:self.dst})
        self.assertEqual(proof[0]['witnesses'],self.rows)

    def test_reject_ambiguity_and_duplicate_resource(self):
        for values,rows in (({self.dst,(0x21800000,123,(),0)},self.rows),
                            ({self.dst},[self.rows[0],self.rows[0]])):
            self.assertEqual(select_repeated({self.src:values},{self.src:rows},{}),({},[]))

    def test_reject_changed_primary_texture_flags_or_unknown_pc_mode(self):
        for dst in ((0x20800000,124,(),0),(0x21800000,123,(),0),
                    (0x20800000,123,(),3),(0x20800000,123,(7,),0)):
            self.assertEqual(select_repeated({self.src:{dst}},{self.src:self.rows},{}),({},[]))

    def test_never_override_exact_graph_evidence(self):
        self.assertEqual(select_repeated({self.src:{self.dst}},{self.src:self.rows},{self.src:self.dst}),({},[]))


if __name__=='__main__':unittest.main()
