#!/usr/bin/env python3
"""Join the verified widget generation with the previous four-archive world."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile

from merge_particle_family_world import world, need, pinned, read_candidate, preserve, validate_particles, GROUPS

OLD={'MODELS.ARC':'019277d3790d5d56b3cb253c90d7cf0d8c194db89e7a299293ff8bdc525dc8dd',
     'QUICKDAT.ARC':'64f7924a172b500b3c20843cd028dcbb632ed3cd546c25f8f70148416d93f490',
     'PCLEFFEC.ARC':'73b5a6169732c5f1d967a8471faa5158855f340407dfc89c55b5dd460338baef',
     'TEXTURES.ARC':'92fdaeaf0bc1e694220dfc48148d7d77d2261926545c6f5439efb3cd53078bab',
     'index.ind':'9f0b981b005f5f6a6426d98945088eb8f0913ce2b605829ffec0a2bf1a935a09'}
NEW={'MODELS.ARC':'64f1115ca06dbd8fea547d677b8184ccf193fc9dfa570306189b43a390f3e5d7',
     'index.ind':'9ed7d34d82f4dbcbb061dbe859a3476409c5709b698211c58b34ad8a1cb46894'}
ADDED={0xd8a11f45,0x898670ad,0xd60db3e7}


def merge(base,old,new):
    p=dict(world.parse_index(base));a=dict(world.parse_index(old['index.ind']));b=dict(world.parse_index(new['index.ind']))
    need(list(p)==list(a)==list(b),'index group order')
    need(all(a[g]==p[g] for g in p if g not in GROUPS) and all(b[g]==p[g] for g in p if g!='Models'),'unexpected index mutation')
    need(len(a['Models'])==2096 and len(b['Models'])==2099 and b['Models'].keys()-a['Models'].keys()==ADDED,'widget inventory')
    preserve(old['MODELS.ARC'],a['Models'],new['MODELS.ARC'],b['Models'])
    final={**a,'Models':b['Models']};files={**old,'MODELS.ARC':new['MODELS.ARC']}
    for g,n in GROUPS.items():
        need(all(final[g].get(k)==v for k,v in p[g].items()),'original resource offset changed')
        world.parse_arc_footer(files[n],final[g])
    index=world.pack_index(list(final.items()));need(world.parse_index(index)==list(final.items()),'combined index roundtrip')
    files['index.ind']=index;return files,final


def prepare(original,previous,widgets,out):
    original,previous,widgets,out=map(lambda p:Path(p).resolve(),(original,previous,widgets,out));root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,original,previous,widgets)),'private new output required')
    files,groups=merge(pinned(original,world.SHA256_PC_INDEX,world.INDEX_LIMIT),read_candidate(previous,OLD),read_candidate(widgets,NEW))
    report={'format':'HulkPC-widget-world-candidate-v1','files':{n:hashlib.sha256(b).hexdigest() for n,b in files.items()},'inventory':{g:len(groups[g]) for g in GROUPS},'particle_dependencies':validate_particles(files['PCLEFFEC.ARC'],groups),'visible_widget_models_added':3,'prior_archive_records_preserved':True,'complete_resource_graph_verified':False,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        for n,b in files.items():(data/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('original','previous','widgets','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.original,a.previous,a.widgets,a.out),indent=2))
