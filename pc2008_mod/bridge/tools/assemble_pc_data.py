#!/usr/bin/env python3
"""Assemble one private direct-Data candidate from verified PC resource generations.
Does not install, convert new payloads, or certify live engine dependencies.
"""
import argparse
import json
from pathlib import Path
import tempfile

import build_hulk_pc_bridge as world
import install_pc_resources as installer
import pc_source_identity as identity

PHYSICS = {'Havoks': 'HAVOKS.ARC', 'HavokMopps': 'HAVOKMOP.ARC'}
PHYSICS_SHA = {
    'index.ind': '2c63282517ec955bb3faaf7ff5765646275104ed6781683b83a7ac079db791a8',
    'HAVOKS.ARC': 'fdde264f9c2c2e2314733d772deff46d33536f48fca4dcd03f4b22bf480dbbd1',
    'HAVOKMOP.ARC': '32350b335f593709143380b75f08e4a9a661f5030248a40e81166a5d74e9a74d',
}
ORIGINAL_PHYSICS_SHA = {
    'HAVOKS.ARC': '3ce309eb6bdc81c05b6133497af0ffeaa62c5ba7a94e3405d4195202cb60a224',
    'HAVOKMOP.ARC': 'd83dfe00cdf38a2518afafc1d7029bfd3085bddf6739ebd17aea2e4a51c2523d',
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def merge_indexes(original, generations):
    names = [name for name, _ in original]
    require(len(names) == 26 and len(set(names)) == 26, 'invalid original groups')
    base = dict(original)
    final, seen = dict(original), set()
    for groups, allowed in generations:
        require([name for name, _ in groups] == names and allowed and
                set(allowed) <= set(base) and not seen.intersection(allowed),
                'incompatible or overlapping index generations')
        for name, rows in groups:
            if name in allowed:
                require(base[name].keys() <= rows.keys(), 'missing original resource ID: '+name)
                final[name] = rows
            else:
                require(rows == base[name], 'unexpected index change: '+name)
        seen.update(allowed)
    return [(name, final[name]) for name in names]


WORLD_GROUPS = {'QuickDatas':'QUICKDAT.ARC','Animations':'ANIMATIO.ARC'}
WORLD_ORIGINAL = {
    'QUICKDAT.ARC':'03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa',
    'ANIMATIO.ARC':'ff2b0c3423e99602d9301f07657d25ea7064ae6f65d713afd2cd9d347ee06bd4',
    'SKELETON.ARC':'4b2c6d1c4989744cce4eff39f63343f982a38718e71b7d2dec9b4e4136e24a02',
    'TONEMAPC.ARC':'be233080f34cbd305758f6f0dbace07436b695ba952a1dc9534668f14029e511',
    'SURFACED.ARC':'ccd309a717a543b90c4f3a92eb22017dd8ae92cf21b9fd79c28bbacf5d016aa3',
    'TEXTURES.ARC':'a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c',
}


def world_generation(candidate, pc_data, base):
    # Import lazily so existing assembly and merge_indexes callers remain
    # independent of the optional experimental world generation.
    from merge_pc_world_candidates import QUICK, SKY, MERGED, SKELETON, MERGED_SKELETON, TONEMAP, MERGED_SKELETON_TONEMAP, SURFACE, BC_TEXTURES, MERGED_SIX, read
    data=Path(candidate)/'Data'
    raw=(data/'index.ind').read_bytes()
    digest=world.hash256(raw)
    variants=[(v,False,False,False) for v,h in MERGED.items() if h==digest]+[(v,True,False,False) for v,h in MERGED_SKELETON.items() if h==digest]+[(v,True,True,False) for v,h in MERGED_SKELETON_TONEMAP.items() if h==digest]+[(v,True,True,True) for v,h in MERGED_SIX.items() if h==digest]
    require(len(variants)==1,'unknown world generation')
    variant,has_skeleton,has_tonemap,has_six=variants[0]
    require(read(data/'index.ind',digest,world.INDEX_LIMIT)==raw,'world index changed')
    pins={'QUICKDAT.ARC':QUICK[variant]['QUICKDAT.ARC'],'ANIMATIO.ARC':SKY['ANIMATIO.ARC']}
    groups=world.parse_index(raw)
    selected=dict(WORLD_GROUPS)
    if has_skeleton:
        selected['Skeletons']='SKELETON.ARC'
        pins['SKELETON.ARC']=SKELETON['SKELETON.ARC']
    if has_tonemap:
        selected['ToneMapCurves']='TONEMAPC.ARC'
        pins['TONEMAPC.ARC']=TONEMAP['TONEMAPC.ARC']
    if has_six:
        selected.update(SurfaceDatas='SURFACED.ARC',Textures='TEXTURES.ARC')
        pins.update({'SURFACED.ARC':SURFACE['SURFACED.ARC'],'TEXTURES.ARC':BC_TEXTURES['TEXTURES.ARC']})
    merge_indexes(base,[(groups,set(selected))])
    for group,name in selected.items():
        original=read(pc_data/name,WORLD_ORIGINAL[name],world.ARC_LIMIT)
        world.parse_arc_footer(original,dict(base)[group])
        payload=read(data/name,pins[name],world.ARC_LIMIT)
        world.parse_arc_footer(payload,dict(groups)[group])
        end=int.from_bytes(original[:4],'little')
        require(payload[4:end]==original[4:end],'original world payload region changed')
    return groups,pins,variant,selected,has_skeleton


def assemble(pc_data, preview, physics, out, world_candidate=None):
    pc_data, preview, physics, out = map(lambda p: Path(p).resolve(), (pc_data, preview, physics, out))
    repo = Path(__file__).resolve().parents[3]
    world_candidate=Path(world_candidate).resolve() if world_candidate is not None else None
    sources=(repo,pc_data,preview,physics)+((world_candidate,) if world_candidate is not None else ())
    require(not out.exists() and all(out != p and p not in out.parents and out not in p.parents
                for p in sources), 'choose a new private output directory')
    pc_index = pc_data/'index.ind'
    original = pc_index.read_bytes()
    require(world.hash256(original) == world.SHA256_PC_INDEX, 'wrong original PC index')
    base = world.parse_index(original)
    report = installer.read_json(preview/'resource_preview.json')
    files = installer.preview_files(preview)
    require(report.get('format') == 'HulkPC-resource-preview-v1' and
            report.get('installed') is False and report.get('live_game_verified') is False and
            report.get('files') == files, 'graphics preview fingerprint mismatch')
    required = identity.required_sources(files)
    identity.verify(pc_index, pc_data, required, report['source_files'])
    graphics = preview/'HulkBridge'/'Data'
    file_hash = {r['path']: r['sha256'] for r in files}
    selected = {g:n for g,n in world.CATEGORIES.items() if 'HulkBridge/Data/'+n in file_hash}
    require(selected and 'HulkBridge/Data/index.ind' in file_hash, 'no native graphics archives')
    gfx_index = graphics/'index.ind'
    raw = gfx_index.read_bytes()
    require(world.hash256(raw) == file_hash['HulkBridge/Data/index.ind'], 'graphics index changed')
    gfx = world.parse_index(raw)
    pdata = physics/'Data'
    require((physics/'HulkBridge.map').read_bytes() ==
            b'HULKBRIDGE-PC-physics-v1\nindex.ind\nHAVOKS.ARC\nHAVOKMOP.ARC\n', 'wrong physics map')
    raw = (pdata/'index.ind').read_bytes()
    require(world.hash256(raw) == PHYSICS_SHA['index.ind'], 'unverified physics index generation')
    phys = world.parse_index(raw)
    generations=[(gfx,set(selected)),(phys,set(PHYSICS))]
    extra={};world_pins={};world_variant=None;has_skeleton=False
    if world_candidate is not None:
        groups,world_pins,world_variant,extra,has_skeleton=world_generation(world_candidate,pc_data,base)
        generations.append((groups,set(extra)))
    final = merge_indexes(base, generations)
    packed = world.pack_index(final)
    require(world.parse_index(packed) == final and len(packed) <= world.INDEX_LIMIT, 'merged index roundtrip')
    out.parent.mkdir(parents=True, exist_ok=True)
    original_rows, final_rows = dict(base), dict(final)
    with tempfile.TemporaryDirectory(prefix='.pc-data-', dir=out.parent) as tmp:
        stage = Path(tmp)/'candidate'
        data = stage/'Data'
        data.mkdir(parents=True)
        inventory = []
        for group, name in sorted((selected | PHYSICS | extra).items()):
            if group in extra:
                source=world_candidate/'Data'/name
                expected=world_pins[name]
            else:
                source = pdata/name if group in PHYSICS else graphics/name
                expected = PHYSICS_SHA[name] if group in PHYSICS else file_hash['HulkBridge/Data/'+name]
            installer.plain(source)
            require(source.stat().st_size <= world.ARC_LIMIT, 'archive size limit')
            payload = source.read_bytes()
            require(world.hash256(payload) == expected, 'archive fingerprint mismatch: '+name)
            world.parse_arc_footer(payload, final_rows[group])
            if group in PHYSICS:
                old = (pc_data/name).read_bytes()
                require(world.hash256(old) == ORIGINAL_PHYSICS_SHA[name], 'wrong original physics archive')
                end, _ = world.parse_arc_footer(old, original_rows[group])
                new_end = int.from_bytes(payload[:4], 'little')
                require(new_end > end and payload[4:end] == old[4:end] and
                        all(final_rows[group][k] == v for k,v in original_rows[group].items()) and
                        all(v[0] >= end for k,v in final_rows[group].items() if k not in original_rows[group]),
                        'physics append-only policy failed')
            (data/name).write_bytes(payload)
            inventory.append({'path':'Data/'+name, 'sha256':expected, 'records':len(final_rows[group])})
        (data/'index.ind').write_bytes(packed)
        inventory.append({'path':'Data/index.ind', 'sha256':world.hash256(packed)})
        identity.verify(pc_index, pc_data, required, report['source_files'])
        for name, expected in ORIGINAL_PHYSICS_SHA.items():
            require(installer.digest(pc_data/name) == expected, 'original physics changed during assembly')
        if world_candidate is not None:
            for name in extra.values():
                require(installer.digest(pc_data/name)==WORLD_ORIGINAL[name],'original world archive changed during assembly')
        result = {'format':'HulkPC-direct-data-candidate-v1', 'files':inventory,
                  'experimental_world_variant':world_variant,'xbox_skeleton_verified':has_skeleton,
                  'xbox_tonemap_verified':'ToneMapCurves' in extra,
                  'native_bc_texture_candidate':'Textures' in extra,
                  'native_surface_candidate':'SurfaceDatas' in extra,
                  'original_index_sha256':world.SHA256_PC_INDEX,
                  'runtime_only_files_excluded':[p for p in file_hash if p.startswith(('HulkBridge/textures/', 'HulkBridge/shaders/'))],
                  'original_files_modified':False, 'complete_engine_dependency_graph_verified':False,
                  'live_game_verified':False, 'installation_approved':False}
        (stage/'data_candidate.json').write_text(json.dumps(result, indent=2)+'\n', encoding='utf-8')
        require(not out.exists(), 'output already exists')
        stage.rename(out)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('pc-data', 'preview', 'physics', 'out'):
        parser.add_argument('--'+name, type=Path, required=True)
    parser.add_argument('--world-candidate',type=Path,help='private pinned QuickData and animation candidate, not installation approval')
    a = parser.parse_args()
    print(json.dumps(assemble(a.pc_data, a.preview, a.physics, a.out,a.world_candidate), indent=2))


if __name__ == '__main__':
    main()
