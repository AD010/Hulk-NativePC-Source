#!/usr/bin/env python3
"""Private offline Category 8 HD RGB extension; no game installation."""
import argparse
from collections import Counter
from contextlib import ExitStack
import hashlib
import json
import mmap
from pathlib import Path
import struct
import tempfile
from stage_hd_priority_generation import (
    groups, packidx, record, footer, packfooter, decode_dataset, encode_dataset, need, sha)
from stage_pc_hd_bc1_rgb import REPORT_SHA, BANK_SHA

BASE_INDEX = "c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2"
BASE_TEXTURES = "74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c"
BASE_DATASETS = "ba6517ef946f341f3614d78de2a0c3f589159746f1de54708528cf9ed029b7be"
CANDIDATE_REPORT = "da74c033844bbd033f1615cfa8caa7a3a7d7d15b7db37e99e1bbc19a5724a7c8"

def build(base_index, base_tex, base_ds, candidates, out):
    base_index,base_tex,base_ds,candidates,out = map(lambda p: Path(p).resolve(),
                                                    (base_index,base_tex,base_ds,candidates,out))
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents
         for p in (root,base_index,base_tex,base_ds,candidates)),'private fresh output required')
    raw=base_index.read_bytes()
    need(sha(raw)==BASE_INDEX,'Category 8 index identity')
    g=groups(raw)
    report=(candidates/'report.json').read_bytes()
    need(sha(report)==CANDIDATE_REPORT,'RGB candidate report identity')
    rep=json.loads(report)
    need(rep['source_report_sha256']==REPORT_SHA and rep['source_bank_sha256']==BANK_SHA,'candidate source identity')
    selected={}
    for row in rep['records']:
        k=row['id']
        need(k in g['Textures'] and k not in selected,'candidate ID')
        p=(candidates/'pc_compatible'/f'{k:08x}.txfl').read_bytes()
        need(len(p)==row['bytes'] and sha(p)==row['native_sha256'],'candidate payload')
        selected[k]=p
    need(len(selected)==60,'candidate coverage')
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack:
        def mapped(path,pin):
            f=stack.enter_context(path.open('rb'))
            m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ))
            need(sha(m)==pin,'archive identity: '+path.name)
            return m
        t=mapped(base_tex,BASE_TEXTURES);d=mapped(base_ds,BASE_DATASETS)
        _,tn=footer(t,g['Textures']);_,dn=footer(d,g['Datasets'])
        for row in rep['records']:
            need(sha(record(t,g['Textures'],row['id']))==row['pc_sha256'],'base texture changed')
        tmp=stack.enter_context(tempfile.TemporaryDirectory(dir=out.parent))
        stage=Path(tmp)/'candidate';stage.mkdir()
        tg={};dg={};changes=Counter();changed=[]
        with (stage/'TEXTURES.ARC').open('w+b') as w:
            w.write(bytes(4))
            for k in sorted(g['Textures'],key=lambda k:g['Textures'][k][0]):
                p=selected[k] if k in selected else record(t,g['Textures'],k)
                tg[k]=(w.tell(),len(p),0);w.write(p)
            end=w.tell();w.write(packfooter(tg,tn,end));w.seek(0);w.write(struct.pack('<I',end))
        ng={**g,'Textures':tg}
        with (stage/'DATASETS.ARC').open('w+b') as w:
            w.write(bytes(4))
            for k in sorted(g['Datasets'],key=lambda k:g['Datasets'][k][0]):
                p=record(d,g['Datasets'],k);name,data=decode_dataset(p,g,k)
                need(encode_dataset(name,data)==p,'base dataset roundtrip')
                dirty=False
                for label,group,rows in data:
                    if group!='Textures':continue
                    for j,(rid,payload) in enumerate(rows):
                        if rid not in selected:continue
                        need(payload==record(t,g['Textures'],rid),'noncanonical embedded selected texture')
                        rows[j]=(rid,selected[rid]);changes[rid]+=1;dirty=True
                if dirty:p=encode_dataset(name,data);changed.append(k)
                need(decode_dataset(p,ng,k)==(name,data),'updated dataset roundtrip')
                dg[k]=(w.tell(),len(p),0);w.write(p)
            end=w.tell();w.write(packfooter(dg,dn,end));w.seek(0);w.write(struct.pack('<I',end))
        ng['Datasets']=dg
        idx=packidx(ng);(stage/'index.ind').write_bytes(idx)
        pins={'index.ind':sha(idx)}
        for file,rows,old in (('TEXTURES.ARC',tg,t),('DATASETS.ARC',dg,d)):
            with (stage/file).open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
                footer(m,rows)
                counted=Counter()
                for k in rows:
                    p=record(m,rows,k)
                    if file=='TEXTURES.ARC':
                        need(p==(selected[k] if k in selected else record(old,g['Textures'],k)),'texture readback')
                    else:
                        original=record(old,g['Datasets'],k)
                        name,data=decode_dataset(p,ng,k)
                        oldname,olddata=decode_dataset(original,g,k)
                        need(name==oldname and len(data)==len(olddata),'dataset envelope drift')
                        for (label,group,rr),(ol,og,orr) in zip(data,olddata):
                            need((label,group)==(ol,og) and len(rr)==len(orr),'dataset group drift')
                            for (rid,v),(oid,ov) in zip(rr,orr):
                                need(rid==oid,'dataset resource order drift')
                                if group=='Textures' and rid in selected:
                                    need(v==selected[rid],'stale embedded selected texture');counted[rid]+=1
                                else:need(v==ov,'unrelated embedded resource changed')
                if file=='DATASETS.ARC':need(counted==changes,'embedded occurrence coverage')
                pins[file]=sha(m)
        result=dict(format='HulkPC-category8-HD-RGB-offline-extension-v1',files=pins,
                    base_index_sha256=BASE_INDEX,texture_count=len(tg),dataset_count=len(dg),
                    selected_ids=sorted(selected),changed_datasets=len(changed),
                    embedded_occurrences=sum(changes.values()),embedded_by_id=dict(sorted(changes.items())),
                    unchanged_other_groups=True,runtime_verified=False,installation_approved=False)
        (stage/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
        stage.rename(out)
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('base-index','base-tex','base-ds','candidates','out'):
        p.add_argument('--'+n,type=Path,required=True)
    print(json.dumps(build(**vars(p.parse_args())),indent=2))
