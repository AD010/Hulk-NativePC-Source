#!/usr/bin/env python3
"""Assemble one private direct-Data candidate from verified PC resource generations.
Does not install, convert new payloads, or certify live engine dependencies.
"""
import argparse
import json
import mmap
import shutil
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
    'DATASETS.ARC':'c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3',
}


def archive_footer(group, archive, rows, extended=False):
    if group == 'Textures' and extended:
        from stage_pc_cube_textures import footer
        return footer(archive, rows)
    return world.parse_arc_footer(archive, rows)


def equal_extent(a, a_offset, b, b_offset, size):
    require(a_offset >= 4 and b_offset >= 4 and size > 0 and
            a_offset + size <= len(a) and b_offset + size <= len(b),
            'invalid compared resource extent')
    block = 8 << 20
    return all(a[a_offset+i:a_offset+min(size, i+block)] ==
               b[b_offset+i:b_offset+min(size, i+block)]
               for i in range(0, size, block))


def verify_preserved_prefix(group, src, dst, old_rows, new_rows, end):
    # Both archive hashes and directories must already have been checked.
    # The original bytes survive even when selected IDs are redirected.
    changed = {k for k,v in old_rows.items() if new_rows.get(k) != v}
    if group == 'Animations':
        require(changed == {0x7e17163e}, 'sky redirect inventory')
    elif group == 'Textures':
        require(len(changed) == 39, 'BC texture redirect inventory')
    else:
        require(not changed, 'original world offsets changed: '+group)
    for key in changed:
        row = new_rows.get(key)
        require(row is not None and row[0] >= end and row[1] > 0 and not row[2],
                'redirected resource extent: %08x' % key)
    require(end == 4 or equal_extent(src, 4, dst, 4, end-4),
            'original world payload changed: '+group)


def verify_texture_superset(preview, preview_rows, candidate, candidate_rows,
                            original=None, original_rows=None):
    # Three-way comparison: unchanged preview records cannot veto a pinned
    # upgrade. A genuine preview modification must survive byte-for-byte.
    _, old_names = archive_footer('Textures', preview, preview_rows)
    _, new_names = archive_footer('Textures', candidate, candidate_rows, True)
    require((original is None) == (original_rows is None), 'incomplete original texture witness')
    orig_names = archive_footer('Textures', original, original_rows)[1] if original is not None else {}
    for key, (offset, size, reserved) in preview_rows.items():
        other = candidate_rows.get(key)
        require(other is not None and not reserved and not other[2] and
                old_names[key] == new_names[key], 'conflicting graphics texture metadata: %08x' % key)
        if size == other[1] and equal_extent(preview, offset, candidate, other[0], size):
            continue
        orig = original_rows.get(key) if original_rows is not None else None
        require(orig is not None and not orig[2] and orig[1] == size and
                old_names[key] == orig_names[key] and
                equal_extent(preview, offset, original, orig[0], size),
                'conflicting graphics texture: %08x' % key)


def latest_world_generation(data, pc_data, base, groups):
    from merge_special_texture_data import DATASET_ARC
    from stage_pc_special_textures import FINAL_ARC
    from merge_extended_texture_data import FILES
    pins = {name: pin for name, pin in FILES.values()}
    pins.update({'TEXTURES.ARC': FINAL_ARC, 'DATASETS.ARC': DATASET_ARC})
    selected = {group: name for group, (name, _) in FILES.items()}
    rows, originals = dict(groups), dict(base)
    require(len(rows['Textures']) == 7209 and len(rows['Datasets']) == 1003,
            'latest resource inventory mismatch')
    merge_indexes(base, [(groups, set(selected))])
    for group, name in selected.items():
        old, new = pc_data/name, data/name
        installer.plain(old)
        installer.plain(new)
        with old.open('rb') as of, new.open('rb') as nf, \
                mmap.mmap(of.fileno(), 0, access=mmap.ACCESS_READ) as src, \
                mmap.mmap(nf.fileno(), 0, access=mmap.ACCESS_READ) as dst:
            require(world.hash256(src) == WORLD_ORIGINAL[name] and
                    world.hash256(dst) == pins[name], 'archive generation mismatch: '+name)
            end, _ = archive_footer(group, src, originals[group])
            archive_footer(group, dst, rows[group], True)
            if group != 'Datasets':
                verify_preserved_prefix(group,src,dst,originals[group],rows[group],end)
            # DATASETS is a separately pinned generation with intentional
            # embedded-resource replacements, not an append-only original ARC.
    return groups, pins, 'seven-special-textures', selected, True


def world_generation(candidate, pc_data, base):
    # Import lazily so existing assembly and merge_indexes callers remain
    # independent of the optional experimental world generation.
    from merge_pc_world_candidates import QUICK, SKY, MERGED, SKELETON, MERGED_SKELETON, TONEMAP, MERGED_SKELETON_TONEMAP, SURFACE, BC_TEXTURES, MERGED_SIX, read
    data=Path(candidate)/'Data'
    raw=(data/'index.ind').read_bytes()
    digest=world.hash256(raw)
    from merge_special_texture_data import MERGED_INDEX
    if digest == MERGED_INDEX:
        return latest_world_generation(data, pc_data, base, world.parse_index(raw))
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


AUDIO = {'WaveBanks':'WAVEBANK.ARC','FmodProjects':'FMODPROJ.ARC'}
AUDIO_SHA = {
    'index.ind':'6a6c649474fa02b7135f86b7cd0ef6166add8ab6fce23e0bd90dc56c61123b9f',
    'WAVEBANK.ARC':'7330cb2fd222431ca451295ea209f31f6674491e338786522d85cac17f0f07e1',
    'FMODPROJ.ARC':'29ccf6200a013749ac0d47bcb9758f4e3ae8338c25632ca70dfb277b3eca53f2',
}
AUDIO_COMPLETE_SHA = {
    'index.ind':'1b4e113856e47c74165187026e9eee65a3b73a9c8b7842017472657ea124a12c',
    'WAVEBANK.ARC':AUDIO_SHA['WAVEBANK.ARC'],
    'FMODPROJ.ARC':'ec21896fe53d4b69645aa5c41faccdcd57d7753ab76eafc3eb35b7318a662398',
    'SOUNDS.ARC':'1c3ad1a988dcffe35510946058dfe52ae9888adefcad14a79527ed180ea14a98',
}
AUDIO_SCUTTLE_SHA = {
    'index.ind':'1725ad0385faa012e68cf813907f28a4842cdc174b2ada017fe27ee636dfd025',
    'WAVEBANK.ARC':'9ace74b9fa9f7f34bcd6f3826b2fdea88ecff449b659c54290752c76a0f7bde1',
    'FMODPROJ.ARC':'d9edea9962f3a1284b02f76509664fb0e6a503e73644973b435491c9756a8514',
    'SOUNDS.ARC':'2f0938e098c05b3ebce2b91b25b77313e422b85de9bffb3e9b17e7a19302d921',
}
AUDIO_SCUTTLE_REDIRECTS = {'WaveBanks':{0xd03e19cb}, 'FmodProjects':{0x775fb2c0}}
AUDIO_PLAYER_SHA = {
    'index.ind':'58206ee06df2c186fe8baf547e882244ec4bd9b2e0f9b4bfa1a782baa9c42922',
    'WAVEBANK.ARC':'5de36f3ea7bf639b0e2334e9ac94542a1910c210f57c556577e08b4286248beb',
    'FMODPROJ.ARC':AUDIO_SCUTTLE_SHA['FMODPROJ.ARC'],
    'SOUNDS.ARC':AUDIO_SCUTTLE_SHA['SOUNDS.ARC'],
}
AUDIO_PLAYER_REDIRECTS = {
    'WaveBanks':{0xd03e19cb,0x3131f624,0x4636c6b2,0xa8706134,0x1734151a,0xa4a038d9,0x79b80e5b},
    'FmodProjects':{0x775fb2c0},
}


def audio_redirects(pins):
    if pins==AUDIO_PLAYER_SHA:return AUDIO_PLAYER_REDIRECTS
    if pins==AUDIO_SCUTTLE_SHA:return AUDIO_SCUTTLE_REDIRECTS
    return {}


AUDIO_ORIGINAL = {
    'WAVEBANK.ARC':'11ab3f9598fbba98f5bc5bb97ccfef7f4d5140ea4d4e2768f4aa928970a019d8',
    'FMODPROJ.ARC':'808024cd0a6953dae8f9ec797a3cd18d7f13b570cef0dc2b9d16a8ceecbb0901',
    'SOUNDS.ARC':'41b4193b1a14914b54f61aad84aa3ee078fa1422c9eb30e3e66ecf8f93cbbe42',
}


def audio_generation(candidate, pc_data, base):
    data=Path(candidate)/'Data'
    installer.plain(data/'index.ind')
    raw=(data/'index.ind').read_bytes()
    digest=world.hash256(raw)
    player=digest==AUDIO_PLAYER_SHA['index.ind']
    scuttle=player or digest==AUDIO_SCUTTLE_SHA['index.ind']
    complete=scuttle or digest==AUDIO_COMPLETE_SHA['index.ind']
    pins=AUDIO_PLAYER_SHA if player else AUDIO_SCUTTLE_SHA if scuttle else AUDIO_COMPLETE_SHA if complete else AUDIO_SHA
    selected=dict(AUDIO)
    if complete:selected['Sounds']='SOUNDS.ARC'
    require(digest==pins['index.ind'],'unknown audio generation')
    groups=world.parse_index(raw)
    merge_indexes(base,[(groups,set(selected))])
    old_rows,new_rows=dict(base),dict(groups)
    require(len(new_rows['WaveBanks'])==439 and len(new_rows['FmodProjects'])==(375 if complete else 374)
            and (not complete or len(new_rows['Sounds'])==(1455 if scuttle else 1454)),'audio inventory mismatch')
    for group,name in selected.items():
        old,new=Path(pc_data)/name,data/name
        installer.plain(old);installer.plain(new)
        with old.open('rb') as of, new.open('rb') as nf, \
                mmap.mmap(of.fileno(),0,access=mmap.ACCESS_READ) as src, \
                mmap.mmap(nf.fileno(),0,access=mmap.ACCESS_READ) as dst:
            require(world.hash256(src)==AUDIO_ORIGINAL[name] and
                    world.hash256(dst)==pins[name],'audio archive identity: '+name)
            end,_=world.parse_arc_footer(src,old_rows[group])
            new_end,_=world.parse_arc_footer(dst,new_rows[group])
            redirects=audio_redirects(pins).get(group,set())
            require({k for k,v in old_rows[group].items() if new_rows[group][k]!=v}==redirects
                    and new_end>end and all(v[0]>=end for k,v in new_rows[group].items()
                                           if k not in old_rows[group] or k in redirects),
                    'audio append-only extents/redirects: '+name)
            require(equal_extent(src,4,dst,4,end-4),'original audio bytes changed: '+name)
    return groups,selected,pins


def assemble(pc_data, preview, physics, out, world_candidate=None, audio_candidate=None, particle_candidate=None):
    pc_data, preview, physics, out = map(lambda p: Path(p).resolve(), (pc_data, preview, physics, out))
    repo = Path(__file__).resolve().parents[3]
    world_candidate=Path(world_candidate).resolve() if world_candidate is not None else None
    audio_candidate=Path(audio_candidate).resolve() if audio_candidate is not None else None
    particle_candidate=Path(particle_candidate).resolve() if particle_candidate is not None else None
    sources=(repo,pc_data,preview,physics)+tuple(p for p in (world_candidate,audio_candidate,particle_candidate) if p is not None)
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
    generations=[(phys,set(PHYSICS))]
    extra={};world_pins={};world_variant=None;has_skeleton=False
    texture_preview_covered=False
    particle_selected={};particle_pins={}
    if world_candidate is not None:
        groups,world_pins,world_variant,extra,has_skeleton=world_generation(world_candidate,pc_data,base)
        if world_variant == 'seven-special-textures' and 'Textures' in selected:
            # Both generations must independently validate before comparing.
            merge_indexes(base, [(gfx,set(selected))])
            preview_texture=graphics/selected['Textures']
            candidate_texture=world_candidate/'Data'/extra['Textures']
            installer.plain(preview_texture)
            installer.plain(candidate_texture)
            original_texture=pc_data/'TEXTURES.ARC'
            installer.plain(original_texture)
            with preview_texture.open('rb') as pf, candidate_texture.open('rb') as cf, \
                    original_texture.open('rb') as of, \
                    mmap.mmap(pf.fileno(),0,access=mmap.ACCESS_READ) as pm, \
                    mmap.mmap(cf.fileno(),0,access=mmap.ACCESS_READ) as cm, \
                    mmap.mmap(of.fileno(),0,access=mmap.ACCESS_READ) as om:
                require(world.hash256(pm)==file_hash['HulkBridge/Data/TEXTURES.ARC'] and
                        world.hash256(cm)==world_pins['TEXTURES.ARC'], 'texture generation changed')
                require(world.hash256(om)==WORLD_ORIGINAL['TEXTURES.ARC'], 'original texture changed')
                verify_texture_superset(pm,dict(gfx)['Textures'],cm,dict(groups)['Textures'],
                                        om,dict(base)['Textures'])
            del selected['Textures']
            gfx=[(g,dict(base)[g] if g=='Textures' else rr) for g,rr in gfx]
            texture_preview_covered=True
        world_merge_groups=groups
        if particle_candidate is not None:
            from merge_breakable_particles import admit
            particle_groups,particle_selected,particle_pins=admit(particle_candidate,pc_data,base,dict(groups)['QuickDatas'])
            require('QuickDatas' in extra,'world QuickData generation absent')
            del extra['QuickDatas']
            world_merge_groups=[(g,dict(base)[g] if g=='QuickDatas' else rr) for g,rr in groups]
        generations.append((world_merge_groups,set(extra)))
    elif particle_candidate is not None:
        from merge_breakable_particles import admit
        particle_groups,particle_selected,particle_pins=admit(particle_candidate,pc_data,base)
    if particle_selected:
        generations.append((particle_groups,set(particle_selected)))
    if selected:
        generations.append((gfx,set(selected)))
    audio_selected={};audio_pins={}
    if audio_candidate is not None:
        audio_groups,audio_selected,audio_pins=audio_generation(audio_candidate,pc_data,base)
        if audio_redirects(audio_pins):
            require(world_variant=='seven-special-textures',
                    'audio redirects require synchronized world DATASETS')
        generations.append((audio_groups,set(audio_selected)))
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
        for group, name in sorted((selected | PHYSICS | extra | audio_selected | particle_selected).items()):
            if group in particle_selected:
                source=particle_candidate/'Data'/name
                expected=particle_pins[name]
            elif group in audio_selected:
                source=audio_candidate/'Data'/name
                expected=audio_pins[name]
            elif group in extra:
                source=world_candidate/'Data'/name
                expected=world_pins[name]
            else:
                source = pdata/name if group in PHYSICS else graphics/name
                expected = PHYSICS_SHA[name] if group in PHYSICS else file_hash['HulkBridge/Data/'+name]
            installer.plain(source)
            if world_variant == 'seven-special-textures' and group in extra:
                # The 1.4 GB pinned texture candidate is direct Data only.
                # Do not change the ASI sidecar limit or read it into RAM.
                from pack_native_texture_archive import LIMIT
                limit = LIMIT if group == 'Textures' else world.ARC_LIMIT
                require(0 < source.stat().st_size <= limit, 'archive size limit')
                dest=data/name
                shutil.copyfile(source,dest)
                with dest.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
                    require(world.hash256(m)==expected, 'archive fingerprint mismatch: '+name)
                    archive_footer(group,m,final_rows[group],True)
                inventory.append({'path':'Data/'+name, 'sha256':expected, 'records':len(final_rows[group])})
                continue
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
        dataset_refresh=None
        if world_variant == 'seven-special-textures':
            from refresh_merged_datasets import synchronize
            source_pins={r['path']:r['sha256'] for r in report['source_files']}
            final_pins={r['path'].rsplit('/',1)[-1]:r['sha256'] for r in inventory}
            refresh_selected=dict(selected)
            if audio_redirects(audio_pins):
                refresh_selected.update({g:audio_selected[g] for g in audio_redirects(audio_pins)})
                source_pins.update({audio_selected[g]:AUDIO_ORIGINAL[audio_selected[g]]
                                    for g in audio_redirects(audio_pins)})
            final,dataset_refresh=synchronize(data,pc_data,groups,final,refresh_selected,
                                              source_pins,final_pins)
            packed=world.pack_index(final)
            require(world.parse_index(packed)==final and len(packed)<=world.INDEX_LIMIT,
                    'refreshed dataset index roundtrip')
            for row in inventory:
                if row['path']=='Data/DATASETS.ARC':
                    row['sha256']=dataset_refresh['sha256']
        (data/'index.ind').write_bytes(packed)
        inventory.append({'path':'Data/index.ind', 'sha256':world.hash256(packed)})
        identity.verify(pc_index, pc_data, required, report['source_files'])
        for name, expected in ORIGINAL_PHYSICS_SHA.items():
            require(installer.digest(pc_data/name) == expected, 'original physics changed during assembly')
        if world_candidate is not None:
            for name in extra.values():
                require(installer.digest(pc_data/name)==WORLD_ORIGINAL[name],'original world archive changed during assembly')
        if audio_candidate is not None:
            for name in audio_selected.values():
                require(installer.digest(pc_data/name)==AUDIO_ORIGINAL[name],'original audio changed during assembly')
        if particle_selected:
            from merge_breakable_particles import ORIGINAL_QUICK, PC_DATASETS
            require(installer.digest(pc_data/'QUICKDAT.ARC')==ORIGINAL_QUICK and
                    installer.digest(pc_data/'DATASETS.ARC')==PC_DATASETS,'original particle witness changed during assembly')
        result = {'format':'HulkPC-direct-data-candidate-v1', 'files':inventory,
                  'experimental_world_variant':world_variant,'xbox_skeleton_verified':has_skeleton,
                  'xbox_tonemap_verified':'ToneMapCurves' in extra,
                  'native_bc_texture_candidate':'Textures' in extra,
                  'native_surface_candidate':'SurfaceDatas' in extra,
                  'native_dataset_candidate':'Datasets' in extra,
                  'native_audio_candidate':audio_candidate is not None,
                  'native_sound_event_candidate':'Sounds' in audio_selected,
                  'native_particle_breakable_candidate':bool(particle_selected),
                  'particle_material_runtime_verified':False,
                  'merged_dataset_refresh':dataset_refresh,
                  'graphics_texture_preview_covered':texture_preview_covered,
                  'original_loader_large_arc_verified':False,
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
    parser.add_argument('--world-candidate',type=Path,help='private pinned world archive candidate, not installation approval')
    parser.add_argument('--audio-candidate',type=Path,help='private pinned wavebank/FEV additions candidate')
    parser.add_argument('--particle-candidate',type=Path,help='pinned normalized particle/BreakableData candidate')
    a = parser.parse_args()
    print(json.dumps(assemble(a.pc_data, a.preview, a.physics, a.out,a.world_candidate,a.audio_candidate,a.particle_candidate), indent=2))


if __name__ == '__main__':
    main()
