#!/usr/bin/env python3
"""Generate private PC-native TXFL overrides from exact original Xbox DDS mip levels.
The resulting group manifest can join converted Models/ShaderEffects in one world package.
Never modifies original archives, copies Xbox headers, or installs game files.
"""
import argparse
import json
import tempfile
from pathlib import Path
import build_hulk_pc_bridge as bridge
import build_texture_cache as cache
import xbox_texture_to_dds as x
from pc_texture_mips import select_pc_mip_blocks

def stage(index,arc,cache_dir,out):
    index_raw=index.read_bytes()
    if bridge.hash256(index_raw)!=bridge.SHA256_PC_INDEX:raise ValueError('wrong original PC index')
    entries=dict(bridge.parse_index(index_raw))['Textures']
    if out.exists():raise ValueError('output exists')
    report=json.loads((cache_dir/'report.json').read_text(encoding='utf-8'))
    records=[];skipped=[];seen=set();mip_subsets=0
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.texture-overrides-',dir=out.parent) as temp, x.ArchiveReader(arc,entries) as reader:
        root=Path(temp)/'complete';root.mkdir()
        for row in report['replacements']:
            key=int(row['resource_hash'],16)
            if key in seen:raise ValueError('duplicate texture replacement identity')
            seen.add(key)
            try:
                original=reader.read(key)
                name,old=cache.pc_dds(original,key)
                if name.decode('ascii')!=row['name']:raise ValueError('resource name mismatch')
                digest=bridge.hash256(old)
                if digest!=row['pc_dds_sha256']:raise ValueError('original DDS digest mismatch')
                new=cache.cache_payload_path(cache_dir,row).read_bytes()
                if bridge.hash256(new)!=row['xbox_dds_sha256']:raise ValueError('replacement DDS digest mismatch')
                w,h,_,_=cache.dds_info(old)
                W,H,_,_=cache.dds_info(new)
                hd=W>w or H>h
                # An HD source may already contain the exact resident PC mips.
                # Preserve the original TXFL but still stage its runtime DDS.
                blocks=select_pc_mip_blocks(old,new,cache.dds_info)
                if hd and blocks==old[128:]:
                    payload=original
                else:
                    payload=bridge.texture_override(original,key,new)
                path=f'{key:08x}.txfl'
                (root/path).write_bytes(payload)
                if cache.dds_info(old)!=cache.dds_info(new):mip_subsets+=1
                record={'resource_hash':key,'pc_payload_path':path,
                    'sha256':bridge.hash256(payload),'dependencies':[],
                    'resident_changed':payload!=original}
                if hd and not row.get('archive_only',False):
                    # World builder verifies the new embedded DDS identity and
                    # exact BC subset before emitting a second runtime cache key.
                    record['runtime_dds_path']=str(cache.cache_payload_path(cache_dir,row).resolve())
                    record['runtime_dds_sha256']=row['xbox_dds_sha256']
                records.append(record)
            except (ValueError,KeyError) as exc:
                skipped.append({'resource_hash':f'{key:08x}','reason':str(exc)})
        manifest={'format':'HulkBridgePC-world-v1','platform':'PC_D3D9','groups':{'Textures':records}}
        (root/'world.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
        (root/'stage_report.json').write_text(json.dumps({'converted':len(records),'source_mip_subsets':mip_subsets,'skipped':skipped,
            'live_game_verified':False},indent=2)+'\n',encoding='utf-8')
        if out.exists():raise ValueError('output exists')
        root.rename(out)
    return len(records)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-arc','cache','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args()
    count=stage(a.pc_index,a.pc_arc,a.cache,a.out)
    print(count,'PC TXFL replacements staged; not installed')
    return 0 if count else 1
if __name__=='__main__':raise SystemExit(main())
