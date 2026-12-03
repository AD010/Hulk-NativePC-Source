#!/usr/bin/env python3
"""Merge independently verified PC QuickData and animation archive candidates.

Never installs files. The combined index retains every original ID.
The fixed pins identify the exact private original-corpus outputs.
"""
import argparse
import json
from pathlib import Path
import tempfile
import build_hulk_pc_bridge as world
from assemble_pc_data import merge_indexes

SKY={'ANIMATIO.ARC':'99f3c0759e2778f0edd0ab6831deb913ec0d97e7b6e273052810b1bce742a1bd',
     'index.ind':'75daca28e972d4961364393d75abcc825f248944c79cc0da3552d66798ebf874'}
QUICK={
 'additions':{'QUICKDAT.ARC':'3af47f88e266c17b75634bedade6401b709dba8d498d3fb8ab06853cb54b7f81',
              'index.ind':'25917dc63b170efe35765d86de27b02978bfbd10db4de1ed937e1623cc18e1a0'},
 'shared':{'QUICKDAT.ARC':'cc68488b91ba1f494561843160f5c16c17cc3389113a6491134bf98cee21ac6b',
           'index.ind':'3f1acd9c3a54fdb1cb059d759ff40c8ed8dfceb43984b23c297215a4c19a95d1'},
}
MERGED={'additions':'af51ca446ac6aff73511439a1f29b222279d351b7bcd6c324bc5b188a2a07124',
        'shared':'24e39702237187fbc7c4687ee9832093b23de6a5d909e0ba1af97645260f4401'}


SKELETON={'SKELETON.ARC':'c695abff162e68141c9dce95c5a53b18049c953a29f2b6112982572b48b6f7f5',
          'index.ind':'76f788fe60b4cb87d55a3ca478b9e4d39d88adf83c9b0b805ac490c580311bf2'}
MERGED_SKELETON={'additions':'2628d6cd92188bc56d879df9151196cdf7a2e0b384c85cbd5ecc298f83585440',
                 'shared':'9edd19cb0ea409fdc66760b35a0291a786f62258b9aabe69896e5c17025aa2a3'}


TONEMAP={'TONEMAPC.ARC':'cc2928cea76ac7df98e7a2f5ffc87b094a3f5f4ef0c8bfec816935ebeb198bc0',
         'index.ind':'260d58957536f93858e35c28501fe4f7306510209edb3ac695d9ee7335d6ac83'}
MERGED_SKELETON_TONEMAP={'additions':'204ba81bed2ca0f667341075165bd7b2810743ee09b7cc17f8df297f30429531',
                         'shared':'b934ac04419982a97e541450e3b61a5bb852a19a375f9c210327cd1ee1968037'}


SURFACE={'SURFACED.ARC':'843b6c96eeafb1fdc9939f1dcb4ba8017ccc3eea32dbc1c567e16da131c90c95',
         'index.ind':'3683aded39a8b128e7d45cce4939207610cc71f722ad85e50ea0348b29638bff'}
BC_TEXTURES={'TEXTURES.ARC':'aba41942064bd82b1fa50d9d2f881ebb4fa2ee7763ec1e77c4040aff773708e9',
             'index.ind':'2c521a03d85828f761f66d1ac2692e33f7c569d96f508a754af78c07382d9a29'}
MERGED_SIX={'additions':'21c6a300f145592f40315feee9f5d43abb580c8cbd12490e465ecc7b3b1104a1',
            'shared':'8eb8aa6caea3ab3b2351f00bc35b2aa0aa98603005bf2c5420504a2a25e5582d'}


def need(ok,msg):
    if not ok:raise ValueError(msg)


def read(path,pin,limit):
    need(path.is_file() and not path.is_symlink() and 0<path.stat().st_size<=limit,'candidate extent')
    data=path.read_bytes();need(world.hash256(data)==pin,'candidate SHA mismatch: '+path.name)
    return data


def merge(original,quick,sky,out,variant,skeleton=None,tonemap=None,surface=None,bc_textures=None):
    original,quick,sky,out=map(lambda p:Path(p).resolve(),(original,quick,sky,out))
    root=Path(__file__).resolve().parents[3]
    skeleton=Path(skeleton).resolve() if skeleton is not None else None
    tonemap=Path(tonemap).resolve() if tonemap is not None else None
    need(tonemap is None or skeleton is not None,'tone-map generation requires verified skeleton generation')
    surface=Path(surface).resolve() if surface is not None else None
    bc_textures=Path(bc_textures).resolve() if bc_textures is not None else None
    need((surface is None)==(bc_textures is None),'surface and BC archive must be selected together')
    need(surface is None or tonemap is not None,'six-archive generation requires skeleton and tone-map')
    sources=(root,original,quick,sky)+tuple(p for p in (skeleton,tonemap,surface,bc_textures) if p is not None)
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents
        for p in sources),'private new output required')
    base=world.parse_index(read(original,world.SHA256_PC_INDEX,world.INDEX_LIMIT))
    q=QUICK[variant]
    sources=[
        (world.parse_index(read(quick/'Data'/'index.ind',q['index.ind'],world.INDEX_LIMIT)),{'QuickDatas'}),
        (world.parse_index(read(sky/'Data'/'index.ind',SKY['index.ind'],world.INDEX_LIMIT)),{'Animations'})]
    archives=[('QuickDatas','QUICKDAT.ARC',quick,q['QUICKDAT.ARC']),
              ('Animations','ANIMATIO.ARC',sky,SKY['ANIMATIO.ARC'])]
    if skeleton is not None:
        sources.append((world.parse_index(read(skeleton/'Data'/'index.ind',SKELETON['index.ind'],world.INDEX_LIMIT)),{'Skeletons'}))
        archives.append(('Skeletons','SKELETON.ARC',skeleton,SKELETON['SKELETON.ARC']))
    if tonemap is not None:
        sources.append((world.parse_index(read(tonemap/'Data'/'index.ind',TONEMAP['index.ind'],world.INDEX_LIMIT)),{'ToneMapCurves'}))
        archives.append(('ToneMapCurves','TONEMAPC.ARC',tonemap,TONEMAP['TONEMAPC.ARC']))
    if surface is not None:
        for group,name,folder,pins in (('SurfaceDatas','SURFACED.ARC',surface,SURFACE),
                                      ('Textures','TEXTURES.ARC',bc_textures,BC_TEXTURES)):
            sources.append((world.parse_index(read(folder/'Data'/'index.ind',pins['index.ind'],world.INDEX_LIMIT)),{group}))
            archives.append((group,name,folder,pins[name]))
    groups=merge_indexes(base,sources)
    index=world.pack_index(groups)
    expected=(MERGED_SIX if surface is not None else MERGED_SKELETON_TONEMAP if tonemap is not None else MERGED_SKELETON if skeleton is not None else MERGED)[variant]
    need(world.hash256(index)==expected and world.parse_index(index)==groups,'combined index identity')
    files={}
    for group,name,rootdir,pin in archives:
        data=read(rootdir/'Data'/name,pin,world.ARC_LIMIT)
        world.parse_arc_footer(data,dict(groups)[group]);files[name]=data
    files['index.ind']=index
    out.parent.mkdir(parents=True,exist_ok=True)
    report={'format':'HulkPC-world-data-candidate-v1','variant':variant,
            'files':{n:world.hash256(b) for n,b in files.items()},
            'original_index_sha256':world.SHA256_PC_INDEX,'runtime_verified':False,
            'installation_approved':False,'xbox_skeleton_verified':skeleton is not None,
            'xbox_tonemap_verified':tonemap is not None,'surface_and_bc_generation':surface is not None,
            'transitive_dependencies_verified':False}
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        for n,b in files.items():(data/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('original','quick','sky','out'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--variant',choices=tuple(QUICK),default='additions')
    p.add_argument('--skeleton',type=Path,help='private verified skeleton additions generation')
    p.add_argument('--tonemap',type=Path,help='private verified tone-map additions generation')
    p.add_argument('--surface',type=Path)
    p.add_argument('--bc-textures',type=Path)
    a=p.parse_args();print(json.dumps(merge(a.original,a.quick,a.sky,a.out,a.variant,a.skeleton,a.tonemap,a.surface,a.bc_textures),indent=2))
