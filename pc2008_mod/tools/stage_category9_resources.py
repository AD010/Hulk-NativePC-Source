#!/usr/bin/env python3
"""Stage the exact private Category 9 PC-compatible HD RGB generation."""
import argparse
import json
from pathlib import Path
import shutil
import tempfile
import stage_category7_resources as common

BASE = dict(common.PINS, **{
    'index.ind':'c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2',
    'MODELS.ARC':'4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1',
    'QUICKDAT.ARC':'e494165f8b3ef1d537fab522d96df25209dbcb378969ce2c49d4127cc59ffefb',
})
UPDATED = {
    'index.ind':'3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce',
    'TEXTURES.ARC':'0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c',
    'DATASETS.ARC':'f200719b6ae59e65578ca017c7a921e33eb92e84494f4f5eff9dda575537c4a3',
}
PINS = dict(BASE, **UPDATED)
MAP = "HULKBRIDGE-PC-hd-rgb-v1\nindex.ind\n"+"\n".join(common.GROUPS)+"\n"
PROFILE = common.PROFILE.replace('Category=7\n','Category=9\n')

def stage(source, updates, out):
    source,updates,out=map(lambda p:Path(p).resolve(),(source,updates,out))
    common.need(source.is_dir() and updates.is_dir() and not out.exists() and
                all(out!=p and out not in p.parents and p not in out.parents for p in (source,updates)),
                'independent private staging directory required')
    common.need(not any(p.name.lower()=='hulk.exe' for p in out.parent.iterdir()) if out.parent.exists() else True,
                'not a game directory')
    # All changed files are complete, verified archives. Every unchanged file
    # must be from the exact Category 8 generation, not a mixed archive set.
    files={n:updates/n if n in UPDATED else source/n for n in PINS}
    common.need(all(p.is_file() for p in files.values()),'missing component')
    for n,p in files.items():common.need(common.digest(p)==PINS[n],'source SHA mismatch: '+n)
    groups=common.index(files['index.ind'].read_bytes())
    common.need(len(groups['Textures'])==7305 and len(groups['Datasets'])==995 and
                len(groups['Models'])==2117 and len(groups['QuickDatas'])==2353,'resource census')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        folder=Path(tmp)/'candidate';data=folder/'HulkBridge'/'Data';data.mkdir(parents=True)
        for n,p in files.items():
            shutil.copyfile(p,data/n)
            common.need(common.digest(data/n)==PINS[n],'staged SHA mismatch: '+n)
        for n,g in common.GROUPS.items():common.validate_arc(data/n,groups[g])
        (folder/'HulkBridge'/'HulkBridge.map').write_bytes(MAP.encode('ascii'))
        (folder/'HulkPC_HD_RGB_Experimental.ini').write_bytes(PROFILE.encode('ascii'))
        result={'format':'HulkPC-category9-private-staging-v1','archive_sha256':PINS,
                'record_counts':{g:len(groups[g]) for g in common.GROUPS.values()},
                'additional_hd_rgb':60,'embedded_replacements':145,'changed_datasets':41,
                'archive_bytes':sum((data/n).stat().st_size for n in PINS),
                'offline_validated':True,'asi_included':False,
                'runtime_verified':False,'installation_approved':False}
        (folder/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
        common.need(not out.exists(),'output exists')
        folder.rename(out)
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('source','updates','out'):p.add_argument('--'+n,type=Path,required=True)
    print(json.dumps(stage(**vars(p.parse_args())),indent=2))
