"""Sequential collision count and native vector trailer regressions."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from model_full_footer_codec import convert, convert_trailer
from test_model_collision_codec import fixture


def multiple(order):
    raw=fixture(order)
    body=raw[100:-16]
    trailer=struct.pack(order+'4I8f',0x5abad902,1,1,1,-0.,1.,2.,1.,3.,4.,5.,1.)
    return raw[:96]+struct.pack(order+'I',2)+body+body+trailer


class FullModelFooter(unittest.TestCase):
    def test_two_graphs_and_both_vector_counts(self):
        pc,xb=multiple('<'),multiple('>')
        native,counts=convert(xb,'>','<')
        self.assertEqual(native,pc)
        self.assertEqual(convert(pc,'<','>'),(xb,counts))
        self.assertEqual(counts['blocks'],2)
        self.assertEqual(counts['vectors'],2)
        self.assertEqual(counts['second_count_nonzero'],1)

    def test_reject_wrong_graph_count_or_truncated_vector(self):
        raw=multiple('>')
        for bad in (raw[:96]+struct.pack('>I',1)+raw[100:],raw[:96]+struct.pack('>I',129)+raw[100:],raw[:-1]):
            with self.assertRaises(ValueError):convert(bad,'>','<')

    def test_reject_nonfinite_or_wrong_trailer(self):
        for raw in (struct.pack('>4I4f',0x5abad902,1,1,0,float('inf'),0.,0.,1.),
                    struct.pack('>4I4f',0x5abad902,2,1,0,0.,0.,0.,1.),
                    struct.pack('>4I4f',0x5abad902,1,0,0,0.,0.,0.,1.)):
            with self.assertRaises(ValueError):convert_trailer(raw,'>','<')


if __name__=='__main__':unittest.main()
