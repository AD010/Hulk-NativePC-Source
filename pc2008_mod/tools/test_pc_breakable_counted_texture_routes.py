import unittest
import struct
from pathlib import Path
from pc_breakable_counted_texture_routes import native_schemas,source_schemas,select_counted_route,SCHEMAS

class CountedRoutes(unittest.TestCase):
    def setUp(self):
        self.source={'class_id':1,'ids':(50,60,70,80)}
        self.native={'class_id':2,'ids':(99,100),'tail':bytes(53)}
        self.source_names={1:(10,20,30,40)}
        self.native_names={2:(30,10)}
    def choose(self):
        return select_counted_route(self.source,self.native,self.source_names,self.native_names)
    def test_two_parameters(self):
        self.assertEqual(self.choose(),(2,(2,0),None,bytes(49)))
    def test_single_parameter(self):
        self.native['ids']=(99,)
        self.assertEqual(self.choose()[1],(2,))
    def test_contradictory_id(self):
        self.native['ids']=(60,100)
        self.assertIsNone(self.choose())
    def test_exact_id(self):
        self.native['ids']=(70,50)
        self.assertEqual(self.choose()[1],(2,0))
    def test_extra_texture(self):
        self.native['tail']=struct.pack('<I',8)+bytes(49)
        self.assertIsNone(self.choose())
    def test_ambiguous_parameter(self):
        self.source_names[1]=(10,20,30,30)
        self.assertIsNone(self.choose())
    def test_missing_parameter(self):
        self.native_names[2]=(12,10)
        self.assertIsNone(self.choose())
    def test_wrong_slot_count(self):
        self.native['ids']=(99,100,101)
        self.assertIsNone(self.choose())
    def test_unknown_class(self):
        self.native['class_id']=3
        self.assertIsNone(self.choose())
    def test_pins(self):
        self.assertEqual(len(SCHEMAS),19)
        self.assertTrue(all(len(x)==64 for x in SCHEMAS))
        with self.assertRaises(ValueError):native_schemas(b'fake',b'fake',{})
        with self.assertRaises(ValueError):source_schemas(b'fake')

if __name__=='__main__':unittest.main()
