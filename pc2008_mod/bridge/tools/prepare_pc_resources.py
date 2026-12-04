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
import pc_source_identity as source_identity
import preview_graphics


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


def stage_remaining_dds(pc_arc,pc_rows,final_arc,final_rows,cache_dir,report,out,*,paired_keys=()):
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
        paired_keys=frozenset(paired_keys)
        for row in report['replacements']:
            key=int(row['resource_hash'],16)
            if row.get('archive_only',False):
                skipped.append({'resource_hash':f'{key:08x}','reason':'archive-only DDS ownership'})
                continue
            if key in paired_keys:
                # Original-hash loose aliases could change artwork while
                # the original model generation is still selected.
                continue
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


def stage_runtime_shaders(manifest,pc_data,original,sidecar):
    """Join explicitly selected native FXC outputs to the same world preview.

    D3D9 uses bytecode identity globally; a matching PS can be shared by
    several effects. Validate all original and virtual owners, not just the
    name on the converter report. Reject changed/ambiguous shader identities
    rather than accidentally applying a second material translation.
    """
    from build_pc_shader_candidates import PC_SHA, PAIRS
    from d3d9_programs import scan_programs, MAX_PROGRAM_BYTES
    from port_xenos_ps import normalize

    manifest=Path(manifest).resolve()
    if manifest.stat().st_size>65536:
        raise ValueError('oversized runtime shader manifest')
    report=json.loads(manifest.read_text(encoding='utf-8'))
    rows=report.get('files')
    if (report.get('format')!='HulkPC-D3D9-experimental-v1' or
        report.get('same_profile_and_abi') is not True or
        not isinstance(rows,list) or not 1<=len(rows)<=len(PAIRS)):
        raise ValueError('invalid original-profile shader candidate manifest')
    original_arc=pc_data/'SHADEREF.ARC'
    if (not 4<=original_arc.stat().st_size<=world.ARC_LIMIT or
        world.hash256(original_arc.read_bytes())!=PC_SHA):
        raise ValueError('wrong original PC shader archive')
    original_rows=original['ShaderEffects']
    virtual_arc=sidecar/'Data'/'SHADEREF.ARC'
    final_rows=(dict(world.parse_index((sidecar/'Data'/'index.ind').read_bytes()))['ShaderEffects']
                if virtual_arc.is_file() else original_rows)
    allowed={name:(key,pc) for name,key,pc,_ in PAIRS}

    def programs(arc,entries):
        found={}
        record_hashes={}
        with x.ArchiveReader(arc,entries) as reader:
            for key in reader.keys_in_file_order():
                raw=reader.read(key)
                record_hashes[key]=world.hash256(raw)
                for start,end,version in scan_programs(raw):
                    if version!=0xffff0200:
                        continue
                    code=raw[start:end]
                    digest=world.hash256(code)
                    if digest not in found:
                        found[digest]=(code,set())
                    found[digest][1].add(key)
        return found,record_hashes

    before,original_effects=programs(original_arc,original_rows)
    after,final_effects=(programs(virtual_arc,final_rows) if virtual_arc.is_file()
                         else (before,original_effects))
    pending={};seen=set()
    for row in rows:
        path=row.get('path')
        match=re.fullmatch(r'HulkBridge/shaders/PS_([0-9a-f]{64})\.bin',path or '')
        effects=row.get('effects')
        if (not match or not isinstance(effects,list) or not effects or
            not all(isinstance(n,str) and n in allowed for n in effects) or
            len(set(effects))!=len(effects) or seen.intersection(effects)):
            raise ValueError('invalid shader effect/path identity')
        digest=match.group(1)
        keys={allowed[n][0] for n in effects}
        if any(allowed[n][1]!=digest for n in effects) or digest in pending:
            raise ValueError('shader candidate does not match original effect')
        seen.update(effects)
        if (digest not in before or digest not in after or
            before[digest][1]!=keys or after[digest][1]!=keys):
            raise ValueError('shader ownership changed or ambiguous in world package')
        # Keeping a PS byte-for-byte does not prove that the paired VS,
        # render states or other material metadata survived a world override.
        # A translated PS was certified against the original effect only.
        if any(original_effects.get(k)!=final_effects.get(k) for k in keys):
            raise ValueError('selected PC shader effect changed in world archive')
        source=(manifest.parent/path).resolve()
        if manifest.parent not in source.parents:
            raise ValueError('shader candidate outside private source directory')
        size=source.stat().st_size
        if (not 12<=size<=MAX_PROGRAM_BYTES or size%4 or
            size!=row.get('bytes')):
            raise ValueError('invalid shader candidate extent')
        code=source.read_bytes()
        expected=row.get('sha256')
        if not isinstance(expected,str) or world.hash256(code)!=expected:
            raise ValueError('shader candidate SHA-256 mismatch')
        original_code=before[digest][0]
        if code==original_code or normalize(original_code,code)!=code:
            raise ValueError('shader candidate changes original profile or ABI')
        pending[digest]=(code,sorted(effects),expected)
    target=sidecar/'shaders'
    target.mkdir(parents=True,exist_ok=False)
    result=[]
    for digest,(code,effects,sha) in sorted(pending.items()):
        name='PS_'+digest+'.bin'
        with (target/name).open('xb') as f:f.write(code)
        result.append({'path':'HulkBridge/shaders/'+name,'effects':effects,
                       'sha256':sha,'bytes':len(code)})
    return result


def prepare(pc_index,pc_data,xb_index,xb_arc,region,out,*,streams=None,samples=None,
            include_same_resolution=False,extra_manifests=(),shader_manifest=None,
            xbox_sign_models=None,xbox_environment_cubes=False,xbox_standalone_textures=False,
            graphics_profile='safe',xbox_extras_models=None,complete_mips=False):
    pc_index,pc_data,xb_index,xb_arc,out=map(lambda p:Path(p).resolve(),
                                             (pc_index,pc_data,xb_index,xb_arc,out))
    repo=Path(__file__).resolve().parents[3]
    if graphics_profile not in preview_graphics.PROFILES:
        raise ValueError('unknown original PC graphics profile')
    mod=Path(__file__).resolve().parents[2]
    default_ini=(mod/'HulkPC.ini').read_text(encoding='utf-8')
    preset=preview_graphics.PROFILES[graphics_profile]
    profile_ini=(mod/'profiles'/preset).read_text(encoding='utf-8') if preset else None
    # Validate profile and default compatibility before converting large archives.
    preview_graphics.compose(default_ini,profile_ini,has_world=False,texture_count=0,
                             include_same_resolution=False,has_shaders=False)
    if out.exists() or out==repo or repo in out.parents or out==pc_data or pc_data in out.parents:
        raise ValueError('choose a new private output outside repository and original Data')
    groups={}
    if extra_manifests:
        groups=world.merge_world_manifests(extra_manifests)
        if 'Textures' in groups:
            raise ValueError('texture manifests must originate from this unified conversion')
    # Fingerprint every original PC file that will be consumed, before decoding.
    source_names=set(source_identity.BASE_NAMES)
    source_names.update(world.CATEGORIES[group] for group in groups)
    if xbox_sign_models is not None or xbox_extras_models is not None:
        source_names.add('MODELS.ARC')
    if shader_manifest is not None:
        source_names.add('SHADEREF.ARC')
    source_pins=source_identity.snapshot(pc_index,pc_data,source_names)
    pc_arc=pc_data/'TEXTURES.ARC'
    original=world.parse_index(pc_index.read_bytes())
    pc_rows=dict(original)['Textures']
    extra_plan=None
    paired_ui_keys=()
    if xbox_extras_models is not None:
        if region!='usa':
            raise ValueError('paired Extras geometry requires the verified USA source')
        import stage_pc_quad_models as quad
        extra_plan=quad.plan(pc_index,xb_index,pc_data/'MODELS.ARC',
                             Path(xbox_extras_models).resolve(),quad.CHANGED_EXTRAS)
        paired_ui_keys=quad.texture_keys(extra_plan[0])
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.pc-resource-',dir=out.parent) as temp:
        root=Path(temp)
        candidate=root/'candidate';candidate.mkdir()
        texture_cache=root/'decoded'
        decoded=cache.build(pc_index,pc_arc,xb_index,xb_arc,streams,region,texture_cache,
            include_same_resolution=include_same_resolution,samples=samples,
            paired_ui_keys=paired_ui_keys,allow_archive_only=True,complete_mips=complete_mips)
        converted=root/'converted'
        staged=txfl.stage(pc_index,pc_arc,texture_cache,converted)
        manifests=list(extra_manifests)
        if staged:manifests.append(converted/'world.json')
        extras_report=None
        paired_keys=set()
        if extra_plan is not None:
            if not staged:
                raise ValueError('paired Extras geometry requires converted artwork in PC TXFL')
            rows, payloads=extra_plan
            texture_manifest=json.loads((converted/'world.json').read_text(encoding='utf-8'))
            accepted, skipped=quad.select_paired(rows,texture_manifest,decoded)
            if not accepted:
                raise ValueError('no Extras models have complete paired PC TXFL artwork; check source streams and same-resolution option')
            # The narrow texture whitelist must not cause an unrelated
            # loose or embedded texture override for a rejected model.
            blocked=quad.remove_unpaired_artwork(rows,accepted,texture_manifest,decoded)
            paired_keys=quad.isolate_paired_artwork(accepted,texture_manifest)
            (converted/'world.json').write_text(json.dumps(texture_manifest,indent=2)+'\n',encoding='utf-8')
            staged=len(texture_manifest['groups']['Textures'])
            manifests.append(quad.publish(accepted,payloads,root/'extras_models'))
            extras_report={'converted_models':len(accepted),'unpaired_models':skipped,
                           'excluded_unpaired_textures':sorted(blocked)}
        if xbox_standalone_textures:
            import stage_pc_standalone_textures as extras
            manifests.append(extras.stage(pc_index,pc_arc,xb_index,xb_arc,region,root/'extra_textures'))
        if xbox_environment_cubes:
            import stage_pc_cube_maps as cubes
            manifests.append(cubes.stage(pc_index,pc_arc,xb_index,xb_arc,region,root/'cubes'))
        if xbox_sign_models is not None:
            if not staged:
                raise ValueError('paired sign TXFL conversion required')
            import stage_pc_sign_uv as sign
            manifests.append(sign.stage(pc_index,pc_data/'MODELS.ARC',xb_index,
                Path(xbox_sign_models).resolve(),region,converted/'world.json',decoded,root/'sign'))
            # Match the Extras policy: never expose Xbox artwork under the
            # original PC texture identity while the old UVs may be active.
            texture_path=converted/'world.json'
            texture_manifest=json.loads(texture_path.read_text(encoding='utf-8'))
            sign_row=sign.paired_texture_row(texture_manifest,decoded)
            if 'runtime_dds_path' in sign_row:
                sign_row['runtime_dds_restored_only']=True
            texture_path.write_text(json.dumps(texture_manifest,indent=2)+'\n',encoding='utf-8')
            paired_keys.add(sign.TEXTURE)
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
                                  sidecar/'textures',paired_keys=paired_keys)
        shaders=(stage_runtime_shaders(shader_manifest,pc_data,dict(original),sidecar)
                 if shader_manifest is not None else [])
        if not world_report and not loose['added'] and not shaders:
            raise ValueError('no compatible resource candidates')
        count=len(list((sidecar/'textures').glob('*.dds')))
        # Keep the safe default unless the caller chose an experimental
        # graphics preset. Actual staged resources determine all bridge flags.
        ini=preview_graphics.compose(default_ini,profile_ini,has_world=world_report is not None,
            texture_count=count,include_same_resolution=include_same_resolution,
            has_shaders=bool(shaders))
        (candidate/'HulkPC.resource-preview.ini').write_text(ini,encoding='utf-8')
        report={'format':'HulkPC-resource-preview-v1','region':region,
                'graphics_profile':graphics_profile,
                'mip_decoder':decoded.get('mip_decoder','legacy_allocation_layout'),
                'decoded_texture_candidates':len(decoded['replacements']),
                'converted_txfl_records':staged,'runtime_dds_files':count,
                'loose_dds':loose,'world':world_report,
                'runtime_shader_candidates':shaders,
                'paired_extras':extras_report,
                'live_game_verified':False,'installed':False}
        from install_pc_resources import preview_files
        report['files']=preview_files(candidate)
        # Refuse a preview if the PC sources changed during conversion.
        source_identity.verify(pc_index,pc_data,source_names,source_pins)
        required=source_identity.required_sources(report['files'])
        if not required <= source_names:
            raise ValueError('resource preview contains an unpinned original PC source')
        report['source_files']=[row for row in source_pins if row['path'] in required]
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
    p.add_argument('--legacy-mip-decoder',action='store_true',
                   help='reproduce older pinned DDS generations instead of all authored mip levels')
    p.add_argument('--graphics-profile',choices=preview_graphics.PROFILES,default='safe',
                   help='explicit experimental 2560x1600 preset or default HUD-safe mode')
    p.add_argument('--manifest',type=Path,action='append',default=[],
                   help='already converted PC model/effect manifests only')
    p.add_argument('--shader-manifest',type=Path,
                   help='explicit original-profile runtime_candidate.json from the private FXC pipeline')
    p.add_argument('--xbox-sign-models',type=Path,
                   help='opt-in matched USA Stark Tower mesh UV + paired source texture')
    p.add_argument('--xbox-extras-models',type=Path,
                   help='opt-in 15 audited USA Extras geometries, only with complete paired artwork')
    p.add_argument('--xbox-environment-cubes',action='store_true',
                   help='import nine source-verified missing USA BC3 environment cube resources')
    p.add_argument('--xbox-standalone-textures',action='store_true',
                   help='import missing USA BC textures with exact native PC standalone templates')
    a=p.parse_args()
    report=prepare(a.pc_index,a.pc_data,a.xb_index,a.xb_arc,a.region,a.out,
                   streams=a.streams,samples=a.samples,
                   include_same_resolution=a.include_same_resolution,extra_manifests=a.manifest,
                   shader_manifest=a.shader_manifest,xbox_sign_models=a.xbox_sign_models,
                   xbox_environment_cubes=a.xbox_environment_cubes,
                   xbox_standalone_textures=a.xbox_standalone_textures,
                   graphics_profile=a.graphics_profile,xbox_extras_models=a.xbox_extras_models,
                   complete_mips=not a.legacy_mip_decoder)
    print(json.dumps({k:report[k] for k in ('decoded_texture_candidates','converted_txfl_records',
                                           'runtime_dds_files','runtime_shader_candidates','live_game_verified')},indent=2))
if __name__=='__main__':main()
