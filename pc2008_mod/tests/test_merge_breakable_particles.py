"""Ensure expanded breakables do not relocate previously staged world records."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
from merge_breakable_particles import normalize, ADDED, world, payload


def archive(records):
    result=bytearray(4);rows={};names={}
    for k,b in records:
        rows[k]=(len(result),len(b),0);names[k]=(str(k).encode('ascii'),bytes(8));result.extend(b)
    end=len(result);result.extend(world.pack_arc_footer(rows,names,end));struct.pack_into('<I',result,0,end)
    return bytes(result),rows


def fixture():
    quick=[(k,struct.pack('<I',k)) for k in range(1,2339)]
    # Insert a new record ahead of the last existing addition in the expanded
    # archive. The normalized generation must instead append it last.
    additions=[(k,b'new'+struct.pack('<I',k)) for k in (2340,2341,2342,2343,2344,0xe8266bf7)]
    pc,pr=archive(quick);old,orr=archive(quick+additions)
    new,nr=archive(quick+additions[:-1]+[(ADDED,b'expanded')]+additions[-1:])
    particles=[(k,b'p'*2063) for k in range(1,311)]
    _,pp=archive(particles);pa,px=archive(particles+[(k,b'x') for k in range(311,347)])
    names=['QuickDatas','PclEffects']+['Fixture%d'%i for i in range(24)]
    def index(q,p):return world.pack_index([(n,q if n=='QuickDatas' else p if n=='PclEffects' else {}) for n in names])
    return index(pr,pp),pc,{'index.ind':index(orr,pp),'QUICKDAT.ARC':old},{'index.ind':index(nr,px),'QUICKDAT.ARC':new,'PCLEFFEC.ARC':pa}


class MergeBreakableParticles(unittest.TestCase):
    def test_preserve_older_offsets_and_payloads(self):
        idx,pc,old,expanded=fixture();result=normalize(idx,pc,old,expanded)
        earlier=dict(world.parse_index(old['index.ind']))['QuickDatas'];later=dict(world.parse_index(result['index.ind']))['QuickDatas']
        self.assertEqual({k:later[k] for k in earlier},earlier)
        self.assertEqual(later[ADDED][0],int.from_bytes(old['QUICKDAT.ARC'][:4],'little'))
        self.assertEqual(payload(result['QUICKDAT.ARC'],later,ADDED),b'expanded')
        self.assertEqual(result['PCLEFFEC.ARC'],expanded['PCLEFFEC.ARC'])

    def test_reject_original_or_prior_addition_mutation(self):
        idx,pc,old,expanded=fixture();rows=dict(world.parse_index(expanded['index.ind']))['QuickDatas']
        for key in (1,0xe8266bf7):
            bad=dict(expanded);raw=bytearray(bad['QUICKDAT.ARC']);raw[rows[key][0]]^=1;bad['QUICKDAT.ARC']=bytes(raw)
            with self.assertRaises(ValueError):normalize(idx,pc,old,bad)

    def test_reject_unrelated_group_changes(self):
        idx,pc,old,expanded=fixture();groups=world.parse_index(expanded['index.ind']);bad=dict(expanded)
        bad['index.ind']=world.pack_index([(g,{1:(4,1,0)} if g=='Fixture0' else r) for g,r in groups])
        with self.assertRaises(ValueError):normalize(idx,pc,old,bad)


if __name__=='__main__':unittest.main()
