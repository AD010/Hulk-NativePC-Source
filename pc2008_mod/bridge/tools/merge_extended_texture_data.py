"""Merge exact extended native texture archive into seven-archive generation.
Private candidate only; no original game modification or install approval.
"""
import argparse,hashlib,json,mmap,shutil,tempfile
from pathlib import Path
import build_hulk_pc_bridge as world
from stage_pc_cube_textures import footer,need,sha

SEVEN_INDEX='dd06029fd220c4344e1791adc40c4cca3a5e5897e83f5210cb6767d3ca559730'
TEXTURE_INDEX='bc2cfdcb43304ec765c9bd7a70c47c9058dd401afa315ea1e4cae0b58b9114c2'
FILES={
 'QuickDatas':('QUICKDAT.ARC','3af47f88e266c17b75634bedade6401b709dba8d498d3fb8ab06853cb54b7f81'),
 'Animations':('ANIMATIO.ARC','99f3c0759e2778f0edd0ab6831deb913ec0d97e7b6e273052810b1bce742a1bd'),
 'Skeletons':('SKELETON.ARC','c695abff162e68141c9dce95c5a53b18049c953a29f2b6112982572b48b6f7f5'),
 'ToneMapCurves':('TONEMAPC.ARC','cc2928cea76ac7df98e7a2f5ffc87b094a3f5f4ef0c8bfec816935ebeb198bc0'),
 'SurfaceDatas':('SURFACED.ARC','843b6c96eeafb1fdc9939f1dcb4ba8017ccc3eea32dbc1c567e16da131c90c95'),
 'Textures':('TEXTURES.ARC','ea89f80286b927fbd48efa154fbf258b369d2d37819b9d13d31f6f9f984bfc4b'),
 'Datasets':('DATASETS.ARC','d93b6759cf8b90d2545901d58e79b8b7648126bc7c9adebb99cb0b021ec041a5'),
}

def merge(seven,textures,out):
    seven,textures,out=map(lambda p:Path(p).resolve(),(seven,textures,out));root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,seven,textures)),'private new output required')
    a=(seven/'Data/index.ind').read_bytes();b=(textures/'Data/index.ind').read_bytes()
    need(sha(a)==SEVEN_INDEX and sha(b)==TEXTURE_INDEX,'candidate index generation')
    g=world.parse_index(a);old=dict(g)['Textures'];new=dict(world.parse_index(b))['Textures']
    need(len(old)==1365 and len(new)==6984 and all(new.get(k)==v for k,v in old.items()),'existing texture offsets changed')
    final=[(k,new if k=='Textures' else r) for k,r in g];idx=world.pack_index(final);need(world.parse_index(idx)==final,'merged index roundtrip')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True);report=[]
        for group,(name,pin) in FILES.items():
            src=(textures if group=='Textures' else seven)/'Data'/name
            need(src.is_file() and not src.is_symlink(),'missing candidate archive')
            dst=data/name;shutil.copyfile(src,dst)
            with dst.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
                need(sha(m)==pin,'archive digest mismatch: '+name)
                rows=dict(final)[group]
                if group=='Textures':footer(m,rows)
                else:world.parse_arc_footer(m,rows)
                report.append({'group':group,'file':name,'size':len(m),'records':len(rows),'sha256':pin})
        (data/'index.ind').write_bytes(idx)
        result={'format':'HulkPC-seven-archive-extended-texture-candidate-v1','files':report,'index_sha256':sha(idx),'texture_ids':len(new),'runtime_verified':False,'installation_approved':False,'complete_dependency_graph_verified':False}
        (stage/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('seven','textures','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(merge(a.seven,a.textures,a.out),indent=2))
