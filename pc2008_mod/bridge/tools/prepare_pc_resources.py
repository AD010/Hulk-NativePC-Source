#!/usr/bin/env python3
"""Prepare a private, coherent original PC graphics resource candidate.

One invocation runs the existing texture decoder, TXFL converter, world
packer and safe loose-DDS staging. Never writes into the game or source
repository; never publishes original game bytes. Not visual acceptance.
"""
import argparse
import json
import re
import struct
import tempfile
from contextlib import ExitStack
from pathlib import Path
import build_hulk_pc_bridge as world
import build_texture_cache as cache
import stage_pc_texture_overrides as txfl
import xbox_texture_to_dds as x


def owner_map(reader):
    result={}
    for key in reader.keys_in_file_order():
        raw=reader.read(key)
        try:
            _,dds=cache.pc_dds(raw,key)
        except (ValueError,struct.error,UnicodeError):
            continue
        result.setdefault(world.hash256(dds),set()).add(key)
    return result


def stage_remaining_dds(pc_arc,pc_rows,final_arc,final_rows,cache_dir,report,out):
    """Stage original-hash HD/art DDS even when no exact TXFL mip fits.

    A hash must belong to exactly the same one resource across the original
    and virtual generations. Otherwise a global D3DX lookup is ambiguous.
    Never replace an existing alias with different content.
    """
    added=0; reused=0; skipped=[]
    with ExitStack() as stack:
        original=stack.enter_context(x.ArchiveReader(pc_arc,pc_rows))
        before=owner_map(original)
        if final_arc==pc_arc and final_rows==pc_rows:
            after=before
        else:
            final=stack.enter_context(x.ArchiveReader(final_arc,final_rows))
            after=owner_map(final)
        seen=set()
        for row in report['replacements']:
            key=int(row['resource_hash'],16)
            digest=row['pc_dds_sha256']
            expected=row['xbox_dds_sha256']
            if key in seen or not all(isinstance(v,str) and re.fullmatch(r'[0-9a-f]{64}',v)
                                       for v in (digest,expected)):
                raise ValueError('invalid texture cache identity')
            seen.add(key)
            name,old=cache.pc_dds(original.read(key),key)
            if name.decode('ascii')!=row['name'] or world.hash256(old)!=digest:
                raise ValueError('original texture cache identity differs')
            if (before.get(digest,set())|after.get(digest,set()))!={key}:
                skipped.append({'resource_hash':f'{key:08x}','reason':'ambiguous generation ownership'})
                continue
            source=cache_dir/(digest+'.dds')
            if not 128<=source.stat().st_size<=x.LIMIT:
                raise ValueError('unsafe loose DDS size')
            data=source.read_bytes()
            if world.hash256(data)!=expected:
                raise ValueError('loose DDS source digest differs')
            w,h,m,fmt=cache.dds_info(old)
            W,H,M,F=cache.dds_info(data)
            if not (fmt==F and W*h==H*w and W>=w and H>=h and M>=m):
                raise ValueError('incompatible loose DDS shape')
            if W==w and H==h and (not report['include_same_resolution'] or old[128:]==data[128:]):
                raise ValueError('unapproved same-size loose DDS')
            out.mkdir(parents=True,exist_ok=True)
            target=out/(digest+'.dds')
            if target.exists():
                if target.read_bytes()!=data:
                    raise ValueError('conflicting combined DDS alias')
                reused+=1
            else:
                with target.open('xb') as f:f.write(data)
                added+=1
    return {'added':added,'reused':reused,'skipped':skipped}


def prepare(pc_index,pc_data,xb_index,xb_arc,region,out,*,streams=None,samples=None,
            include_same_resolution=False,extra_manifests=()):
    pc_index,pc_data,xb_index,xb_arc,out=map(lambda p:Path(p).resolve(),
                                             (pc_index,pc_data,xb_index,xb_arc,out))
    repo=Path(__file__).resolve().parents[3]
    if out.exists() or out==repo or repo in out.parents or out==pc_data or pc_data in out.parents:
        raise ValueError('choose a new private output outside repository and original Data')
    if extra_manifests:
        groups=world.merge_world_manifests(extra_manifests)
        if 'Textures' in groups:
            raise ValueError('texture manifests must originate from this unified conversion')
    pc_arc=pc_data/'TEXTURES.ARC'
    original=world.parse_index(pc_index.read_bytes())
    pc_rows=dict(original)['Textures']
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.pc-resource-',dir=out.parent) as temp:
        root=Path(temp)
        candidate=root/'candidate';candidate.mkdir()
        texture_cache=root/'decoded'
        decoded=cache.build(pc_index,pc_arc,xb_index,xb_arc,streams,region,texture_cache,
            include_same_resolution=include_same_resolution,samples=samples)
        converted=root/'converted'
        staged=txfl.stage(pc_index,pc_arc,texture_cache,converted)
        manifests=list(extra_manifests)
        if staged:manifests.append(converted/'world.json')
        sidecar=candidate/'HulkBridge'
        world_report=None
        if manifests:
            world_report=world.build_world_package(pc_index,pc_data,manifests,sidecar)
        else:
            sidecar.mkdir()
        final_arc=sidecar/'Data'/'TEXTURES.ARC'
        if final_arc.is_file():
            final_rows=dict(world.parse_index((sidecar/'Data'/'index.ind').read_bytes()))['Textures']
        else:
            final_arc=pc_arc;final_rows=pc_rows
        loose=stage_remaining_dds(pc_arc,pc_rows,final_arc,final_rows,texture_cache,decoded,
                                  sidecar/'textures')
        if not world_report and not loose['added']:
            raise ValueError('no compatible resource candidates')
        count=len(list((sidecar/'textures').glob('*.dds')))
        # The candidate is independent of original Xbox archives at runtime.
        # Keep the HUD-safe default; no changes to the user's installed INI.
        ini=(Path(__file__).resolve().parents[2]/'HulkPC.ini').read_text(encoding='utf-8')
        settings={'EnableResourceBridge':int(world_report is not None),
                  'EnableXboxTextureCache':int(count>0),'EnableXboxArchiveTextures':0,
                  'EnableXboxPersistentTextureCache':0,
                  'EnableXboxSameResolutionTextures':int(include_same_resolution)}
        for key,value in settings.items():
            ini,n=re.subn(r'(?m)^'+re.escape(key)+r'=\d+$',f'{key}={value}',ini)
            if n!=1:raise ValueError('candidate INI setting drift: '+key)
        (candidate/'HulkPC.resource-preview.ini').write_text(ini,encoding='utf-8')
        report={'format':'HulkPC-resource-preview-v1','region':region,
                'decoded_texture_candidates':len(decoded['replacements']),
                'converted_txfl_records':staged,'runtime_dds_files':count,
                'loose_dds':loose,'world':world_report,
                'live_game_verified':False,'installed':False}
        (candidate/'resource_preview.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        if out.exists():raise ValueError('output already exists')
        candidate.rename(out)
    return report


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('pc-index','pc-data','xb-index','xb-arc','out'):
        p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--region',choices=x.INDEX_HASHES,required=True)
    streams=p.add_mutually_exclusive_group()
    streams.add_argument('--streams',type=Path)
    streams.add_argument('--samples',type=Path)
    p.add_argument('--include-same-resolution',action='store_true')
    p.add_argument('--manifest',type=Path,action='append',default=[],
                   help='already converted PC model/effect manifests only')
    a=p.parse_args()
    report=prepare(a.pc_index,a.pc_data,a.xb_index,a.xb_arc,a.region,a.out,
                   streams=a.streams,samples=a.samples,
                   include_same_resolution=a.include_same_resolution,extra_manifests=a.manifest)
    print(json.dumps({k:report[k] for k in ('decoded_texture_candidates','converted_txfl_records',
                                           'runtime_dds_files','live_game_verified')},indent=2))
if __name__=='__main__':main()
