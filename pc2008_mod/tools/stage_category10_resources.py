#!/usr/bin/env python3
"""Stage the verified HD + 162 direct breakable closure candidate.

Category 10 is an opt-in PC compatibility generation, not full Xbox rendering.
Requires all 13 exact source files; never copies into an installed game.
"""
import argparse
import json
from pathlib import Path
import shutil
import tempfile
import stage_category7_resources as common
from stage_category9_rigid_index import MODELS, QUICK

PINS=dict(common.PINS, **{
    'index.ind':'a5cfe50f121cc4513d940f712dc630527181b7967d9b4c8d8d36b5ba14b3dd8d',
    'MODELS.ARC':MODELS,
    'QUICKDAT.ARC':QUICK,
    'TEXTURES.ARC':'0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c',
    'DATASETS.ARC':'f200719b6ae59e65578ca017c7a921e33eb92e84494f4f5eff9dda575537c4a3',
})
MAP='HULKBRIDGE-PC-hd-rigid-v1\nindex.ind\n'+'\n'.join(common.GROUPS)+'\n'
PROFILE=common.PROFILE.replace('Category=7\n','Category=10\n')


def stage(source, output):
    source,output=map(lambda p:Path(p).resolve(),(source,output))
    common.need(source.is_dir() and not output.exists() and source!=output and
                source not in output.parents and output not in source.parents,'fresh private output required')
    common.need(not output.parent.exists() or not any(p.name.lower()=='hulk.exe' for p in output.parent.iterdir()),
                'not a game directory')
    files={n:source/n for n in PINS}
    common.need(all(p.is_file() for p in files.values()),'missing generation component')
    for n,p in files.items():common.need(common.digest(p)==PINS[n],'source SHA mismatch '+n)
    groups=common.index(files['index.ind'].read_bytes())
    common.need(len(groups['Models'])==2221 and len(groups['QuickDatas'])==2381 and
                len(groups['Textures'])==7305 and len(groups['Datasets'])==995,'resource census')
    output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        candidate=Path(tmp)/'candidate';data=candidate/'HulkBridge'/'Data';data.mkdir(parents=True)
        for n,p in files.items():
            shutil.copyfile(p,data/n)
            common.need(common.digest(data/n)==PINS[n],'staged SHA mismatch '+n)
        for n,g in common.GROUPS.items():common.validate_arc(data/n,groups[g])
        (candidate/'HulkBridge'/'HulkBridge.map').write_bytes(MAP.encode('ascii'))
        (candidate/'HulkPC_HD_Rigid_Experimental.ini').write_bytes(PROFILE.encode('ascii'))
        result=dict(format='HulkPC-category10-private-staging-v1',archive_sha256=PINS,
                    record_counts={g:len(groups[g]) for g in common.GROUPS.values()},
                    archive_bytes=sum((data/n).stat().st_size for n in PINS),
                    source_direct_dependency_closure=162,source_breakable_total=818,
                    additional_hd_rgb=60,additional_rigid_models=104,additional_quickdata=28,
                    offline_validated=True,asi_included=False,runtime_verified=False,
                    installation_approved=False)
        (candidate/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
        common.need(not output.exists(),'output already exists')
        candidate.rename(output)
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
    print(json.dumps(stage(**vars(p.parse_args())),indent=2))
