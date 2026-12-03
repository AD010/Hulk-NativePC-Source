"""Merge the pinned special-texture and Dataset additions generations.
Preserves existing archive offsets and checks every directory under one index.
Private candidate only; the original engine loader has not been tested.
"""
import argparse,hashlib,json,mmap,shutil,tempfile
from pathlib import Path
import build_hulk_pc_bridge as world
from stage_pc_cube_textures import footer,need,sha
from merge_extended_texture_data import FILES,SEVEN_INDEX
from stage_pc_special_textures import FINAL_ARC,FINAL_INDEX
BASE_INDEX='ad66e0799477b52b1b9e66c1b83c825aff8c02f5baccbe3b4a1ef701e65e6ce4'
DATASET_INDEX='252447ef1a2158a1e4b62727bee5b870e3fd712d619f1919c1a49440a1ae54fa'
DATASET_ARC='7483626c27903b3c421cc4a05acd0aaddc2ed8a04add7c0da3e1a85be9b83a18'
MERGED_INDEX='b4feb4c88ee093c82fb494f5409b7fa50c3bb8db2a88081019a1dc5584026785'

def merge(base,textures,datasets,out):
    base,textures,datasets,out=map(lambda p:Path(p).resolve(),(base,textures,datasets,out))
    root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,base,textures,datasets)),'private new output required')
    bi,ti,di=((p/'Data/index.ind').read_bytes() for p in (base,textures,datasets))
    need(tuple(map(sha,(bi,ti,di)))==(BASE_INDEX,FINAL_INDEX,DATASET_INDEX),'generation index mismatch')
    groups=world.parse_index(bi);a=dict(groups);b=dict(world.parse_index(ti));c=dict(world.parse_index(di))
    need(len(b['Textures'])==7209 and all(b['Textures'].get(k)==v for k,v in a['Textures'].items()),'existing texture offsets changed')
    need(len(c['Datasets'])==1003 and all(c['Datasets'].get(k)==v for k,v in a['Datasets'].items()),'existing dataset offsets changed')
    need(all(c[k]==v for k,v in a.items() if k!='Datasets'),'unexpected dataset index changes')
    final=[(name,b[name] if name=='Textures' else c[name] if name=='Datasets' else rows) for name,rows in groups]
    idx=world.pack_index(final);need(sha(idx)==MERGED_INDEX and world.parse_index(idx)==final,'merged index identity')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True);report=[]
        for group,(name,pin) in FILES.items():
            source=base/'Data'/name
            if group=='Textures':source=textures/'Data'/name;pin=FINAL_ARC
            if group=='Datasets':source=datasets/'Data'/name;pin=DATASET_ARC
            need(source.is_file() and not source.is_symlink(),'source archive missing')
            dst=data/name;shutil.copyfile(source,dst)
            with dst.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
                need(sha(m)==pin,'archive digest mismatch: '+name)
                rows=dict(final)[group]
                (footer if group=='Textures' else world.parse_arc_footer)(m,rows)
                report.append({'group':group,'file':name,'size':len(m),'records':len(rows),'sha256':pin})
        (data/'index.ind').write_bytes(idx)
        result={'format':'HulkPC-seven-special-texture-candidate-v1','files':report,'index_sha256':sha(idx),'total_bytes':sum(x['size'] for x in report)+len(idx),'runtime_verified':False,'installation_approved':False,'complete_dependency_graph_verified':False}
        (stage/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('base','textures','datasets','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(merge(a.base,a.textures,a.datasets,a.out),indent=2))
