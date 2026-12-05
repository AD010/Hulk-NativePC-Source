import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import sys
import tempfile
import types
import unittest
from unittest.mock import patch


def digest(p): return hashlib.sha256(p.read_bytes()).hexdigest()

def groups(b):
    o = struct.unpack_from('<53I', b, 4); out = {}
    for a,c,e in zip(o[::2],o[1::2],o[2::2]):
        n, = struct.unpack_from('<I', b,c); keys=struct.unpack_from(f'<{n}I',b,c+4)
        out[b[a:c].split(b'\0')[0].decode()] = {k:struct.unpack_from('<III',b,c+4+4*n+12*i) for i,k in enumerate(keys)}
    return out

class Test(unittest.TestCase):
    def setUp(self):
        # Real project dependencies are imported in repository; fixtures isolate
        # the new staging logic from the pinned multi-gigabyte generation.
        import stage_pc_copyin as m
        self.m=m; self.tmp=tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.root=Path(self.tmp.name); self.src=self.root/'source'; self.src.mkdir(); self.asi=self.root/'asi'; self.asi.mkdir()
        self.idx=self.root/'original.ind'; self.idx.write_bytes(b'original'); self.out=self.root/'output'
        self.groups={'Models':{},'QuickDatas':{},'Textures':{},'Datasets':{},'Other':{1:(4,4,0)}}
        self.new={**self.groups,'Models':dict.fromkeys(range(1,2222),(4,4,0)), 'QuickDatas':dict.fromkeys(range(1,2382),(4,4,0)), 'Textures':dict.fromkeys(range(1,7306),(4,4,0)), 'Datasets':dict.fromkeys(range(1,996),(4,4,0))}
        names={'MODELS.ARC':'Models','QUICKDAT.ARC':'QuickDatas','TEXTURES.ARC':'Textures','DATASETS.ARC':'Datasets'}
        for n in ['index.ind',*names]: (self.src/n).write_bytes(n.encode())
        for n in ('HulkPC.asi','dinput8.dll'): (self.asi/n).write_bytes(n.encode())
        (self.asi/'HulkPC.ini').write_text('[Graphics]\nenablexboxtexturecache=1\nExperimentalSharedSM3Draw=1\n[ResourceBridge]\nEnableResourceBridge=1\n')
        self.rows=[{'path':p.name,'sha256':digest(p)} for p in self.asi.iterdir()]
        for obj,k,v in [(m,'ORIGINAL_INDEX_SHA',digest(self.idx)),(m,'PINS',{p.name:digest(p) for p in self.src.iterdir()}),(m.common,'GROUPS',names),(m.common,'index',lambda b:self.groups if b==b'original' else self.new),(m.common,'validate_arc',lambda p,r:None),(m,'candidate_files',lambda p:self.rows)]:
            a=patch.object(obj,k,v); a.start();self.addCleanup(a.stop)
    def test_stage(self):
        m=self.m; r=m.stage(self.src,self.idx,self.asi,self.out)
        self.assertEqual((self.out/'Data/MODELS.ARC').read_bytes(),b'MODELS.ARC')
        self.assertIn('EnableResourceBridge=0',(self.out/'HulkPC.ini').read_text()); self.assertIn('ExperimentalSharedSM3Draw=0',(self.out/'HulkPC.ini').read_text())
        self.assertIn('DirectDataGeneration=10',(self.out/'HulkPC.ini').read_text())
        self.assertIn('ExperimentalWorldOwnerCapture=0',(self.out/'HulkPC.ini').read_text())
        self.assertFalse(r['installation_approved']);self.assertEqual(r['changed_groups'],['Datasets','Models','QuickDatas','Textures'])
        self.assertEqual({n:digest(self.out/n) for n in r['files']},r['files'])
    def test_mixed_index_rejected(self):
        self.new['Other']={2:(4,4,0)}
        with self.assertRaises(ValueError): self.m.stage(self.src,self.idx,self.asi,self.out)
        self.assertFalse(self.out.exists())
    def test_removed_original_id(self):
        self.groups['Models']={99999:(4,4,0)}
        with self.assertRaises(ValueError): self.m.stage(self.src,self.idx,self.asi,self.out)
    def test_tampered_arc(self):
        (self.src/'MODELS.ARC').write_bytes(b'bad')
        with self.assertRaises(ValueError): self.m.stage(self.src,self.idx,self.asi,self.out)
    def test_geometry_incomplete(self):
        geo=self.root/'geo';geo.mkdir()
        with self.assertRaises((ValueError,OSError)): self.m.stage(self.src,self.idx,self.asi,self.out,geo)
        self.assertFalse(self.out.exists())
    def test_duplicate_ini_key(self):
        p=self.asi/'HulkPC.ini';p.write_text('[Graphics]\nEnableXboxTextureCache=1\nenablexboxtexturecache=0\n')
        self.rows=[{'path':p.name,'sha256':digest(p)} for p in self.asi.iterdir()]
        with self.assertRaises(ValueError): self.m.stage(self.src,self.idx,self.asi,self.out)
        self.assertFalse(self.out.exists())

if __name__=='__main__': unittest.main()
