import unittest
from unittest.mock import patch
import struct
from pc_breakable_observed_numeric_routes import *


class ObservedNumericTests(unittest.TestCase):
    def setUp(self):
        with patch('pc_breakable_observed_numeric_routes.authenticate_numeric', return_value={}):
            self.r=ObservedNumericRoutes(b'unit',b'unit',b'unit')
        self.route=(NATIVE_CLASS,(0,),None,bytes(49));self.role=((b'decl',32,False),)
        self.a=dict(class_id=CLASSES[0],body=bytes(8),name=b'mat',w=(0,)*11,ids=(3,))
        self.b=dict(self.a,class_id=NATIVE_CLASS)

    def row(self, model, scalar):
        a=dict(self.a,tail=struct.pack('>5I',1,1,1,*scalar))
        self.r.rows[model,0]=(a['class_id'],a['w'][9],a['tail']);return a

    def witness(self):
        for k,scalar in enumerate(((7,8),(7,9),(7,8))):
            a=self.row(k,scalar);self.r.observe(k,0,a,self.b,self.role,self.role,self.route)

    def test_exact_observed_values_only(self):
        self.witness();a=self.row(9,(7,9));self.assertEqual(self.r.select(9,0,a,self.role)[1],{self.route})
        a=self.row(9,(8,9));self.assertEqual(self.r.select(9,0,a,self.role)[1],set())

    def test_reject_wrong_source_identity(self):
        self.witness();a=self.row(9,(7,9));a['tail']=bytes(20)
        with self.assertRaises(ValueError): self.r.select(9,0,a,self.role)

    def test_failed_observation_vetoes(self):
        self.witness();a=self.row(9,(7,9));self.r.observe(9,0,a,self.b,self.role,self.role,None)
        self.assertEqual(self.r.select(9,0,a,self.role)[1],set())

    def test_unobserved_scalar_and_role(self):
        a=self.row(9,(7,9));self.assertEqual(self.r.select(9,0,a,self.role)[1],set())
        self.witness();self.assertEqual(self.r.select(9,0,a,())[1],set())

    def test_wrong_image(self):
        with self.assertRaises(ValueError): ObservedNumericRoutes(b'x',b'x',b'x')


if __name__ == '__main__': unittest.main()
