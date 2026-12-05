import configparser
import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import stage_pc_copyin as m


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


class StagePair(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.base, self.overlay, self.banks, self.asi = [self.root / n for n in ('base','overlay','banks','asi')]
        for p in (self.base,self.overlay,self.banks,self.asi): p.mkdir()
        self.out = self.root / 'result'
        self.orig = self.root / 'orig.ind'; self.orig.write_bytes(b'original')
        self.groups = {'MODELS.ARC':'Models','QUICKDAT.ARC':'QuickDatas','HAVOKS.ARC':'Havoks',
                       'TEXTURES.ARC':'Textures','DATASETS.ARC':'Datasets'}
        for n in ('index.ind',*self.groups): (self.base/n).write_bytes(('base:'+n).encode())
        for n in m.STAGE_PAIR_PINS: (self.overlay/n).write_bytes(('new:'+n).encode())
        for n in m.STAGE_PAIR_OWNER_BANKS: (self.banks/n).write_bytes(('bank:'+n).encode())
        for n in ('HulkPC.asi','dinput8.dll'): (self.asi/n).write_bytes(n.encode())
        (self.asi/'HulkPC.ini').write_text('[ResourceBridge]\nEnableResourceBridge=1\n[Graphics]\nExperimentalSharedSM3Draw=1\n')
        self.original = {g:{} for g in self.groups.values()}
        self.new = {g:dict.fromkeys(range(1,n+1),(4,4,0)) for g,n in
                    zip(self.original,(2279,2400,1746,7305,995))}
        self.rows = [{'path':p.name,'sha256':digest(p)} for p in self.asi.iterdir()]
        for obj,k,v in [(m,'ORIGINAL_INDEX_SHA',digest(self.orig)),
                        (m,'PINS',{p.name:digest(p) for p in self.base.iterdir()}),
                        (m,'STAGE_PAIR_PINS',{p.name:digest(p) for p in self.overlay.iterdir()}),
                        (m,'STAGE_PAIR_OWNER_BANKS',{p.name:digest(p) for p in self.banks.iterdir()}),
                        (m.common,'GROUPS',self.groups),
                        (m.common,'index',lambda b:self.original if b==b'original' else self.new),
                        (m.common,'validate_arc',lambda p,r:None),
                        (m,'candidate_files',lambda p:self.rows)]:
            a=patch.object(obj,k,v); a.start(); self.addCleanup(a.stop)

    def stage(self, banks=True):
        return m.stage(self.base,self.orig,self.asi,self.out,stage_pair=self.overlay,
                       owner_banks=self.banks if banks else None)

    def profile(self):
        cfg=configparser.ConfigParser(); cfg.read(self.out/'HulkPC.ini')
        return cfg

    def test_capture(self):
        r=self.stage()
        self.assertEqual(r['direct_data_generation'],11)
        self.assertEqual(r['source_breakable_direct_closure'],181)
        self.assertTrue(r['owner_capture_requested'])
        self.assertFalse(r['runtime_verified'])
        self.assertFalse(r['installation_approved'])
        for p in self.overlay.iterdir(): self.assertEqual((self.out/'Data'/p.name).read_bytes(),p.read_bytes())
        for p in self.banks.iterdir(): self.assertEqual((self.out/'HulkBridge/SM3'/p.name).read_bytes(),p.read_bytes())
        for n in ('TEXTURES.ARC','DATASETS.ARC'):
            self.assertEqual((self.out/'Data'/n).read_bytes(),(self.base/n).read_bytes())
        cfg=self.profile()
        self.assertEqual(cfg.getint('ResourceBridge','DirectDataGeneration'),11)
        self.assertFalse(cfg.getboolean('ResourceBridge','EnableResourceBridge'))
        self.assertTrue(cfg.getboolean('Graphics','ExperimentalWorldOwnerCapture'))
        self.assertFalse(cfg.getboolean('Graphics','ExperimentalSharedSM3Draw'))
        self.assertEqual(r['files'],{n:digest(self.out/n) for n in r['files']})

    def test_capture_not_requested(self):
        r=self.stage(False)
        self.assertFalse(r['owner_capture_requested'])
        self.assertFalse(self.profile().getboolean('Graphics','ExperimentalWorldOwnerCapture'))

    def test_mixed_overlay(self):
        (self.overlay/'HAVOKS.ARC').write_bytes((self.base/'HAVOKS.ARC').read_bytes())
        with self.assertRaises(ValueError): self.stage()
        self.assertFalse(self.out.exists())

    def test_bad_base(self):
        (self.base/'DATASETS.ARC').write_bytes(b'changed')
        with self.assertRaises(ValueError): self.stage()
        self.assertFalse(self.out.exists())

    def test_mixed_bank(self):
        (self.banks/'HSM3OWN4.bin').write_bytes(b'older version')
        with self.assertRaises(ValueError): self.stage()
        self.assertFalse(self.out.exists())

    def test_owner_without_overlay(self):
        with self.assertRaises(ValueError):
            m.stage(self.base,self.orig,self.asi,self.out,owner_banks=self.banks)
        self.assertFalse(self.out.exists())

    def test_wrong_census(self):
        self.new['Havoks'].pop(1746)
        with self.assertRaises(ValueError): self.stage()
        self.assertFalse(self.out.exists())


if __name__ == '__main__':
    unittest.main()
