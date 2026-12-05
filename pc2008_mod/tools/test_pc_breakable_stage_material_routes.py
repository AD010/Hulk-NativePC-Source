import copy
import struct
import unittest
from unittest.mock import patch
from pc_breakable_stage_material_routes import *


def source(name,tail,ids=(11,22,33,*SOURCE_END_IDS)):
    return dict(name=name,w=(0,0,0xffffffff,0x3dcccccd,0,1,0,0),class_id=SOURCE_CLASS,ids=ids,tail=tail,body=SOURCE_PREFIX+struct.pack('>I',len(ids))+struct.pack('>5I',*ids)+tail)


def native(a):
    tail=struct.pack('<I',0)+struct.pack('<2f',1,1)+bytes(20)+bytes([1,1,128])+struct.pack('<3f',1,1,1)+bytes(6)
    assert len(tail)==53
    return dict(name=a['name'],w=a['w'],class_id=NATIVE_CLASS,ids=(a['ids'][0],),tail=tail,body=struct.pack('<2I',1,a['ids'][0])+tail)


class StageWitness(unittest.TestCase):
    def setUp(self):
        self.names=(b'p_city_trashcan_centralparka_unbroken',b'p_city_trashcan_centralparka_destroyed')
        self.a=source(b'mat',BEFORE);self.b=source(b'mat',AFTER);self.na=native(self.a);self.nb=native(self.b)
        self.signature=((1,2),((3,),(4,)));self.pair=(ORIGINAL_PAIR,self.signature)
        self.native_pair=(ORIGINAL_PAIR,((0,),((1,),(2,))))
        self.raw=b'fixture original qd';self.pin=hashlib.sha256(self.raw).hexdigest()
        self.patch=patch('pc_breakable_stage_material_routes.ORIGINAL_PC_QD_SHA',self.pin);self.patch.start();self.addCleanup(self.patch.stop)
        self.new_names=(b'p_city_trashcan_test_unbroken',b'p_city_trashcan_test_destroyed')
        self.new_pair=((10,20),self.signature)
        self.x=source(b'blinn1',BEFORE,(44,55,66,*SOURCE_END_IDS));self.y=source(b'blinn2',AFTER,self.x['ids']);self.nx=native(self.x)

    def witness(self):return TrashcanStageRoutes(self.pair,self.native_pair,self.raw,self.names,(self.a,self.b),(self.na,self.nb),(SOURCE_ROLE,SOURCE_ROLE),(NATIVE_ROLE,NATIVE_ROLE))
    def select(self,w):return w.select(self.new_pair,self.new_names,(self.x,self.y),(SOURCE_ROLE,SOURCE_ROLE),self.nx,NATIVE_ROLE)
    def test_exact(self):
        w=self.witness();r,ids=self.select(w);self.assertEqual(r,{w.route});self.assertEqual(ids,set(ORIGINAL_PAIR));self.assertEqual(w.route[:3],(NATIVE_CLASS,(0,),None))
    def test_source_changes_rejected(self):
        w=self.witness()
        for field,value in [('tail',BEFORE),('class_id',0x4d82b383),('ids',(1,2,3,*SOURCE_END_IDS)),('w',(0,0,0xffffffff,0,0,1,2,0)),('body',b'bad')]:
            y=self.y.copy();y[field]=value
            self.assertEqual(w.select(self.new_pair,self.new_names,(self.x,y),(SOURCE_ROLE,SOURCE_ROLE),self.nx,NATIVE_ROLE),(set(),set()))
    def test_stage_changes_rejected(self):
        w=self.witness()
        for pair,names,role in [(None,self.new_names,SOURCE_ROLE),(((10,20),((0,),((0,),))),self.new_names,SOURCE_ROLE),(self.new_pair,(b'p_city_vendor_unbroken',b'p_city_vendor_destroyed'),SOURCE_ROLE),(self.new_pair,self.new_names,((SOURCE_DECL,32,True),))]:
            self.assertEqual(w.select(pair,names,(self.x,self.y),(SOURCE_ROLE,role),self.nx,NATIVE_ROLE),(set(),set()))
    def test_candidate_before_rejected(self):
        w=self.witness();n=self.nx.copy();n['ids']=(55,)
        self.assertEqual(w.select(self.new_pair,self.new_names,(self.x,self.y),(SOURCE_ROLE,SOURCE_ROLE),n,NATIVE_ROLE),(set(),set()))
        n=self.nx.copy();n['name']=b'other';self.assertEqual(w.select(self.new_pair,self.new_names,(self.x,self.y),(SOURCE_ROLE,SOURCE_ROLE),n,NATIVE_ROLE),(set(),set()))
    def test_original_veto(self):
        self.nb['body']+=b'x'
        with self.assertRaises(ValueError):self.witness()
    def test_original_qd_identity(self):
        self.raw+=b'x'
        with self.assertRaises(ValueError):self.witness()

if __name__=='__main__':unittest.main()
