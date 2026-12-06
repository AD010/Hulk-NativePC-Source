#!/usr/bin/env python3
"""Build a SAFE virtual original-PC EoR index + one ARC from PC-compatible resources.

No Xbox payload endian swapping or replacement without format validation.
Only the exact original 2008 PC index/ARC can be input. Original files untouched.
The output is a separate game-relative HulkBridge/ directory for optional ASI.
"""
from __future__ import annotations
import argparse, hashlib, json, os, re, struct, tempfile
from pathlib import Path

SHA256_PC_INDEX = '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
# File basename to original PC index group, allow only formats we validate.
CATEGORIES = {'ShaderEffects': 'SHADEREF.ARC', 'Models': 'MODELS.ARC', 'Textures': 'TEXTURES.ARC'}
HEADER = b'HULKBRIDGE-PC-v1\n'
# Limits match the runtime PC bridge's index and ARC readers. Resource counts
# are bounded by the final byte layout, not an arbitrary 1000-record batch.
ARC_LIMIT = 512 << 20
INDEX_LIMIT = 8 << 20
FOOTER_LIMIT = 8 << 20
MAX_GROUP_RECORDS = 100000
PAYLOAD_LIMITS = {'Models': 32 << 20, 'ShaderEffects': 1 << 20, 'Textures': 64 << 20}


def hash256(data): return hashlib.sha256(data).hexdigest()


def parse_index(data: bytes):
    if not 24 <= len(data) <= (8<<20): raise ValueError('Bad PC index size')
    count = struct.unpack_from('<I',data,0)[0]
    if count != 52: raise ValueError('Unexpected original PC category count')
    offsets = list(struct.unpack_from('<%dI' % (count+1),data,4))
    if (offsets[0] != 4+4*(count+1) or offsets[-1] != len(data)-4 or
        any(x>=y for x,y in zip(offsets,offsets[1:])) or
        struct.unpack_from('<I',data,len(data)-4)[0] != 1000):
        raise ValueError('Corrupt original PC group offsets/footer')
    groups=[]
    for j in range(0,count,2):
        a,b,c=offsets[j:j+3]
        name=data[a:b].split(b'\0',1)[0].decode('ascii')
        if not name or '\\' in name or '/' in name:raise ValueError('Unsafe PC group')
        n=struct.unpack_from('<I',data,b)[0]
        if c-b != 4+16*n:raise ValueError('Invalid PC resource table')
        ids=struct.unpack_from('<%dI'%n,data,b+4) if n else ()
        if any(ids[k] >= ids[k+1] for k in range(n-1)):
            raise ValueError('Invalid PC resource ordering')
        props={key:struct.unpack_from('<III',data,b+4+n*4+12*i)
               for i,key in enumerate(ids)}
        groups.append((name,props))
    return groups


def pack_index(groups):
    count=len(groups)*2
    if count!=52: raise ValueError('Unrecognized PC category structure')
    output=bytearray(4+4*(count+1)); offsets=[]
    for name,entries in groups:
        offsets.append(len(output))
        raw=name.encode('ascii')+b'\x00'
        output.extend(raw)
        output.extend(b'\x00'*((-len(raw))%4))
        offsets.append(len(output))
        ids=sorted(entries)
        output.extend(struct.pack('<I',len(ids)))
        for h in ids:output.extend(struct.pack('<I',h))
        for h in ids:output.extend(struct.pack('<III',*entries[h]))
    offsets.append(len(output));output.extend(struct.pack('<I',1000))
    struct.pack_into('<I',output,0,count)
    struct.pack_into('<%dI'%(count+1),output,4,*offsets)
    return bytes(output)


def crc_hash(name):
    import zlib
    return zlib.crc32(name.upper().encode('ascii')) & 0xffffffff


def validate_model(payload:bytes,resource_id:int):
    if len(payload)<18 or payload[:6]!=b'\x01\x00\x00\x00\x00\x00':
        raise ValueError('Not a PC EoR Models record (Xbox endianness?)')
    terminator=payload.find(b'\0',6,min(len(payload),256))
    if terminator<7 or terminator+6>len(payload):raise ValueError('Invalid original model name')
    name=payload[6:terminator].decode('ascii')
    if not re.fullmatch(r'[A-Za-z0-9_\-. ]+',name):raise ValueError('Invalid original model name characters')
    if payload[terminator+1] not in (0,3):raise ValueError('Unsupported original EoR model kind')
    n=struct.unpack_from('<I',payload,terminator+2)[0]
    if n>1024:raise ValueError('Suspicious original model surface count')
    if n and not b'\x00' in payload[terminator+6:terminator+260]:
        raise ValueError('Missing first original PC material name')
    if resource_id!=crc_hash(name) and (resource_id!=0x21e3a96c or name!='hulk_front-end_model'):
        raise ValueError('Model resource ID does not match original model name')


def validate_effect(payload:bytes, resource_id:int):
    if not 160<=len(payload)<(1<<20):raise ValueError('Invalid D3D9 ShaderEffect length')
    # Shader code must be PC D3D9 with actual CTAB reflection, not Xenos code.
    end=payload.find(b'\0',0,128)
    if end<1:raise ValueError('Original PC ShaderEffect has no name')
    name=payload[:end].decode('ascii')
    if resource_id!=crc_hash(name):raise ValueError('Effect ID does not match original PC name')
    # Inspect real version/comment/instruction boundaries rather than any
    # occurrence of the ASCII marker, which may appear in immediate data.
    from d3d9_programs import scan_programs,VERSIONS
    programs=list(scan_programs(payload))
    if not 2<=len(programs)<=256:
        raise ValueError('Original PC ShaderEffect lacks bounded D3D9 VS/PS pairs')
    vs=sum(VERSIONS[v]=='VS' for _,_,v in programs)
    ps=len(programs)-vs
    if vs!=ps:raise ValueError('PC ShaderEffect has unpaired VS/PS binaries')
    if payload[:1] in (b'\0',b'\xff') or b'\x10\x2a\x11' in payload:
        raise ValueError('Xbox Xenos ShaderEffect data not accepted in PC index')



def texture_override(original:bytes, key:int, new_dds:bytes):
    """Replace BC blocks using exact source mips in the original PC envelope."""
    from build_texture_cache import pc_dds, dds_info
    from pc_texture_mips import select_pc_mip_blocks
    name, old=pc_dds(original,key)
    blocks=select_pc_mip_blocks(old,new_dds,dds_info)
    if old[128:]==blocks:
        raise ValueError('Identical texture BC blocks')
    offset=len(original)-len(old)
    result=original[:offset+128]+blocks
    if len(result)!=len(original) or pc_dds(result,key)[0]!=name:
        raise ValueError('Unexpected PC TXFL layout change')
    return result

def validate_texture_override(original, incoming, key):
    from build_texture_cache import pc_dds
    _,dds=pc_dds(incoming,key)
    if texture_override(original,key,dds)!=incoming:
        raise ValueError('PC TXFL prefix/header modification forbidden')

def parse_arc_footer(arc:bytes, entries:dict):
    if len(arc)<8 or len(arc)>ARC_LIMIT:
        raise ValueError('Invalid PC EoR ARC size')
    directory=struct.unpack_from('<I',arc,0)[0]
    if directory<4 or directory+4>len(arc) or len(arc)-directory>FOOTER_LIMIT:
        raise ValueError('Original PC ARC directory offset is invalid')
    count=struct.unpack_from('<I',arc,directory)[0]
    if count!=len(entries) or count>MAX_GROUP_RECORDS:raise ValueError('ARC footer and PC index entry counts disagree')
    # Replacing one texture inside a private ARC copy is only safe when
    # every original resource owns a distinct, bounded extent.
    previous_end=4
    for offset,size,reserved in sorted(entries.values()):
        if reserved or not size or offset<previous_end or offset+size>directory:
            raise ValueError('Overlapping or invalid PC ARC record extents')
        previous_end=offset+size
    if previous_end!=directory:
        raise ValueError('PC ARC indexed end does not match directory')
    at=directory+4
    result={}
    previous=-1
    for i in range(count):
        if at+12>len(arc):raise ValueError('Truncated EoR ARC entry')
        key,offset,size=struct.unpack_from('<III',arc,at)
        at+=12
        # The 240-byte name limit excludes its terminating NUL (find end is exclusive).
        end=arc.find(b'\0',at,min(len(arc),at+241))
        if end<at+1:raise ValueError('Malformed original ARC resource name')
        name=arc[at:end]
        at=end+1
        if at+8>len(arc):raise ValueError('Truncated EoR ARC resource timestamp')
        timestamp=arc[at:at+8]
        at+=8
        if key<=previous or entries.get(key)!=(offset,size,0) or not name:
            raise ValueError('ARC directory is inconsistent with PC index')
        previous=key
        result[key]=(name,timestamp)
    if any(arc[at:]):raise ValueError('Unknown nonzero PC ARC trailing metadata')
    # Original Windows EoR ARC is padded to a 32-byte boundary.
    if len(arc)%32 or len(arc)-at>=32:raise ValueError('Unexpected PC ARC alignment')
    return directory,result

def pack_arc_footer(entries:dict, names:dict, base_offset:int):
    data=bytearray(struct.pack('<I',len(entries)))
    for key in sorted(entries):
        offset,size,reserved=entries[key]
        if reserved or key not in names:raise ValueError('Unverified EoR archive directory record')
        name,timestamp=names[key]
        if not name or len(name)>240 or b'\0' in name or len(timestamp)!=8:
            raise ValueError('Invalid original resource name / timestamp')
        data+=struct.pack('<III',key,offset,size)+name+b'\0'+timestamp
    data+=b'\0'*(-(base_offset+len(data))%32)
    return data

def build(base_index:Path,base_arc:Path,manifest:Path,output_dir:Path):
    raw_index=base_index.read_bytes()
    if hash256(raw_index)!=SHA256_PC_INDEX:
        raise ValueError('Base index is not the verified original 2008 PC index')
    groups=parse_index(raw_index)
    info=json.loads(manifest.read_text(encoding='utf-8'))
    if info.get('format')!='HulkBridgePC-v1' or info.get('platform')!='PC_D3D9':
        raise ValueError('Must provide converted PC-target resources, NOT Xbox ARC')
    selected=info.get('category')
    if selected not in CATEGORIES:raise ValueError('No PC resource format validator for '+str(selected))
    if selected=='Textures' and info.get('world_transaction') is not True:
        raise ValueError('Texture ARC requires coherent world package mode')
    mapping=dict(groups)
    original=mapping[selected]
    arc=base_arc.read_bytes()
    if len(arc)>512*1024*1024 or len(arc)<4:
        raise ValueError('Unsafe PC ARC size')
    if any(not(4<=off<=len(arc) and size<=len(arc)-off and not reserved)
           for off,size,reserved in original.values()):
        raise ValueError('Original ARC incompatible with PC index category')
    directory,names=parse_arc_footer(arc,original)
    # Verify ARC internal directory roundtrip BEFORE creating any files.
    original_repacked=pack_arc_footer(original,names,directory)
    if original_repacked != arc[directory:]:
        raise ValueError('Original ARC resource directory encoding drift')
    if output_dir.exists() and any(output_dir.iterdir()):
        raise ValueError('Refusing to overwrite an existing virtual bridge package')
    substitutions=info.get('records')
    if not isinstance(substitutions,list) or not 1<=len(substitutions)<=MAX_GROUP_RECORDS:
        raise ValueError('No explicit converted PC records supplied')
    from stage_pc_standalone_textures import SOURCE_FIELDS,verify_batch
    source_records=[r for r in substitutions if any(field in r for field in SOURCE_FIELDS)]
    if source_records and selected!='Textures':
        raise ValueError('Standalone texture source fields require Textures group')
    extra_standalone=verify_batch(arc,original,source_records,manifest.parent)
    new=dict(original)
    new_arc=bytearray(arc[:directory])
    original_bytes=len(arc)
    changes=[]
    replaced_ranges=[]
    seen=set()
    for r in substitutions:
        value=r.get('resource_hash')
        key=int(value,0) if isinstance(value,str) else value
        if not isinstance(key,int) or not 0<key<=0xffffffff or key in seen:
            raise ValueError('Duplicate/invalid target resource hash')
        seen.add(key)
        path=Path(r['pc_payload_path'])
        if not path.is_absolute():path=(manifest.parent/path).resolve()
        if not 0<path.stat().st_size<=PAYLOAD_LIMITS[selected]:
            raise ValueError('Unsafe converted PC payload length')
        src=path.read_bytes()
        if not 0<len(src)<=PAYLOAD_LIMITS[selected]:raise ValueError('Unsafe converted PC payload length')
        if hash256(src)!=r.get('sha256'):
            raise ValueError('PC payload SHA-256 does not match supplied manifest')
        if selected=='Models':validate_model(src,key)
        elif selected=='ShaderEffects':validate_effect(src,key)
        else:
            if key not in original:
                # Extra native texture records are accepted only after
                # independent conversion from the pinned source family.
                if key in extra_standalone:
                    if hash256(src)!=extra_standalone[key]:
                        raise ValueError('Extra texture differs from original source conversion')
                else:
                    from stage_pc_cube_maps import TEMPLATE_KEY,validate_extra_cube
                    if (TEMPLATE_KEY not in original or 'runtime_dds_path' in r or
                        'runtime_dds_sha256' in r):
                        raise ValueError('No original PC cube envelope or invalid extra texture alias')
                    off,size,_=original[TEMPLATE_KEY]
                    validate_extra_cube(src,key,arc[off:off+size])
            else:
                off,size,_=original[key]
                resident=arc[off:off+size]
                if src==resident and r.get('runtime_dds_path') and r.get('runtime_dds_sha256'):
                    # The world builder validates the complete HD source,
                    # mip subset and ownership before publishing aliases.
                    changes.append({'resource_hash':f'0x{key:08X}',
                                    'kind':'runtime_only','payload_bytes':len(src),'sha256':hash256(src)})
                    continue
                validate_texture_override(resident,src,key)
        # TXFL validation above proves identical envelope, header and size.
        # Modify only the independent virtual ARC copy, retaining original
        # offsets and avoiding hundreds of MB of unreachable texture data.
        # Models/effects and authenticated extra textures append new records.
        if selected=='Textures' and key in original:
            pos,size,_=original[key]
            if len(src)!=size:raise ValueError('PC TXFL size changed')
            new_arc[pos:pos+size]=src
            replaced_ranges.append((pos,pos+size))
        else:
            pos=len(new_arc)
            if pos+len(src)+4>ARC_LIMIT:raise ValueError('Virtual PC ARC exceeds runtime limit')
            new_arc.extend(src)
        if key not in names:
            name_start=6 if selected=='Models' else (4 if selected=='Textures' else 0)
            nend=src.find(b'\0',name_start)
            name=src[name_start:nend]
            names[key]=(name,b'\0'*8)
        else:
            # Replacements must preserve original source resource name.
            name_start=6 if selected=='Models' else (4 if selected=='Textures' else 0)
            nend=src.find(b'\0',name_start)
            incoming=src[name_start:nend]
            if incoming!=names[key][0]:
                raise ValueError('Replacement PC resource name mismatch')
        new[key]=(pos,len(src),0)
        changes.append({'resource_hash':f'0x{key:08X}',
                        'kind':'override' if key in original else 'extra',
                        'payload_bytes':len(src),'sha256':hash256(src)})
    if len(new)>MAX_GROUP_RECORDS:raise ValueError('Virtual PC group exceeds record limit')
    new_directory_at=len(new_arc)
    footer=pack_arc_footer(new,names,new_directory_at)
    if len(footer)>FOOTER_LIMIT or new_directory_at+len(footer)>ARC_LIMIT:
        raise ValueError('Virtual PC ARC exceeds runtime directory/size limit')
    new_arc.extend(footer)
    struct.pack_into('<I',new_arc,0,new_directory_at)
    modified=[(name,new if name==selected else records) for name,records in groups]
    new_index=pack_index(modified)
    again=parse_index(new_index)
    if again!=modified:
        raise ValueError('Virtual PC index roundtrip mismatch')
    # Every byte outside the validated TXFL replacement ranges remains
    # identical (apart from the directory pointer). Use views to avoid
    # allocating two additional archive-sized buffers during verification.
    cursor=4
    old_view=memoryview(arc);new_view=memoryview(new_arc)
    for begin,end in sorted(replaced_ranges):
        if begin<cursor or old_view[cursor:begin]!=new_view[cursor:begin]:
            raise ValueError('Source PC archive data unexpectedly modified')
        cursor=end
    if old_view[cursor:directory]!=new_view[cursor:directory]:
        raise ValueError('Source PC archive data unexpectedly modified')
    del old_view,new_view
    parse_arc_footer(new_arc,new)
    output_dir.mkdir(parents=True,exist_ok=False)
    (output_dir/'data').mkdir()
    (output_dir/'index.ind').write_bytes(new_index)
    (output_dir/'data'/CATEGORIES[selected]).write_bytes(new_arc)
    # Plugin whitelist is deliberately short and cannot include arbitrary paths.
    (output_dir/'HulkBridge.map').write_bytes(
        HEADER+('index.ind\n'+CATEGORIES[selected]+'\n').encode('ascii'))
    report={'category':selected,'archive':CATEGORIES[selected],
            'records':changes,'original_index_sha256':hash256(raw_index),
            'virtual_index_sha256':hash256(new_index),'virtual_arc_sha256':hash256(new_arc),
            'original_archive_bytes':original_bytes,
            'virtual_archive_bytes':len(new_arc),'original_index_entries':len(original),
            'virtual_index_entries':len(new),'converted_pc_content_only':True,
            'live_pc_loader_verified':False}
    (output_dir/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    return report


def resource_key(value):
    key=int(value,0) if isinstance(value,str) else value
    if type(key) is not int or not 0<key<=0xffffffff:
        raise ValueError('Invalid dependency resource hash')
    return key

def stage_runtime_texture_aliases(original_arc, original_entries, final_arc, final_entries,
                                  records, output_dir):
    """Preserve HD lookup for both original and restored PC TXFL identities.

    The D3DX hook looks up DDS byte identity, not the resource CRC. Refuse
    aliases owned by another texture in either the original or final archive:
    the disk cache can also be used with the resource bridge switched off.
    No graphics/game verification is implied by these checks.
    """
    requests=[]
    for row in records:
        if 'runtime_dds_path' in row or 'runtime_dds_sha256' in row:
            path=row.get('runtime_dds_path')
            digest=row.get('runtime_dds_sha256')
            if not isinstance(path,str) or not path or not isinstance(digest,str) or not re.fullmatch(r'[0-9a-f]{64}',digest):
                raise ValueError('Invalid runtime DDS alias source')
            restored_only=row.get('runtime_dds_restored_only',False)
            if type(restored_only) is not bool:
                raise ValueError('Invalid restored-generation alias policy')
            requests.append((resource_key(row['resource_hash']),Path(path),digest,restored_only))
    result={'written':0,'original_written':0,'skipped':[]}
    if not requests:
        return result
    from build_texture_cache import pc_dds, dds_info
    from pc_texture_mips import select_pc_mip_blocks
    import xbox_texture_to_dds as x

    def owners(reader):
        found={}
        for key in reader.keys_in_file_order():
            # An I/O failure is fatal; unsupported formats are not aliasable.
            raw=reader.read(key)
            try:
                _,dds=pc_dds(raw,key)
            except (ValueError,struct.error,UnicodeError):
                continue
            found.setdefault(hash256(dds),set()).add(key)
        return found

    with x.ArchiveReader(original_arc,original_entries) as original_reader, \
         x.ArchiveReader(final_arc,final_entries) as final_reader:
        before=owners(original_reader)
        after=owners(final_reader)
        for key,path,expected,restored_only in requests:
            _,original=pc_dds(original_reader.read(key),key)
            _,embedded=pc_dds(final_reader.read(key),key)
            # World archives may be disabled or the loader may select the original
            # generation. A standalone HD cache must work for either identity.
            aliases=[]
            for kind,dds in (('restored',embedded),('original',original)):
                digest=hash256(dds)
                if restored_only and (kind=='original' or before.get(digest,set())):
                    result['skipped'].append({'resource_hash':f'{key:08x}',
                        'identity':kind,'reason':'paired geometry requires restored generation'})
                    continue
                if (before.get(digest,set()) | after.get(digest,set())) != {key}:
                    result['skipped'].append({'resource_hash':f'{key:08x}',
                        'identity':kind,'reason':'ambiguous DDS ownership'})
                    continue
                aliases.append((kind,digest))
            if not aliases:
                continue
            if not 128<=path.stat().st_size<=x.LIMIT:
                raise ValueError('Unsafe runtime DDS source size')
            source=path.read_bytes()
            if hash256(source)!=expected:
                raise ValueError('Runtime DDS source SHA-256 differs')
            w,h,_,_=dds_info(embedded)
            W,H,_,_=dds_info(source)
            if W<=w and H<=h:
                raise ValueError('Runtime DDS alias does not improve resolution')
            if select_pc_mip_blocks(embedded,source,dds_info)!=embedded[128:]:
                raise ValueError('Runtime DDS source does not contain exact restored PC mip blocks')
            output_dir.mkdir(exist_ok=True)
            for kind,digest in aliases:
                # Both identities are checked against both generations before
                # writing. Do not duplicate a file if the digests happen to match.
                target=output_dir/(digest+'.dds')
                if target.exists():
                    if target.read_bytes()!=source:
                        raise ValueError('Conflicting runtime DDS alias')
                else:
                    with target.open('xb') as f:
                        f.write(source)
                result['written' if kind=='restored' else 'original_written']+=1
    return result


def merge_world_manifests(manifests):
    """Resolve every payload relative to its own converter output directory."""
    batches={}
    owners=set()
    for manifest in manifests:
        manifest=Path(manifest)
        info=json.loads(manifest.read_text(encoding='utf-8'))
        if info.get('format')!='HulkBridgePC-world-v1' or info.get('platform')!='PC_D3D9':
            raise ValueError('Expected a PC-target world conversion manifest')
        groups=info.get('groups')
        if not isinstance(groups,dict) or not groups or any(k not in CATEGORIES for k in groups):
            raise ValueError('Unsupported converted world archive group')
        for group,records in groups.items():
            if not isinstance(records,list) or not records:
                raise ValueError('Invalid converted group')
            for row in records:
                key=resource_key(row['resource_hash'])
                if (group,key) in owners:
                    raise ValueError('Duplicate converted resource across world manifests')
                owners.add((group,key))
                item=dict(row)
                for field in ('pc_payload_path','runtime_dds_path','source_xbox_index_path','source_xbox_arc_path'):
                    if field in item:
                        if not isinstance(item[field],str) or not item[field]:
                            raise ValueError('Invalid converted payload path')
                        item[field]=str((manifest.parent/Path(item[field])).resolve())
                batches.setdefault(group,[]).append(item)
    if not batches:
        raise ValueError('No world conversion manifests supplied')
    return batches


def build_world_package(base_index:Path, pc_data:Path, manifest:Path, output:Path):
    """One coherent PC index + all converted ARC groups, never a partial mix.
    Declared links are a conversion contract, NOT inferred object/VM semantics.
    Only currently supported PC payload types are accepted.
    """
    raw=base_index.read_bytes()
    if hash256(raw)!=SHA256_PC_INDEX:
        raise ValueError('Wrong original PC index')
    original=dict(parse_index(raw))
    manifests=(manifest,) if isinstance(manifest,(str,Path)) else manifest
    batches=merge_world_manifests(manifests)
    if output.exists():
        raise ValueError('Refusing to replace a previous package')
    # Check all explicitly declared graph edges against the FINAL namespace.
    # Shared CRCs in different groups are distinct resource identities.
    final_ids={name:set(rows) for name,rows in original.items()}
    normalized={}
    for group,records in batches.items():
        if not isinstance(records,list) or not 1<=len(records)<=MAX_GROUP_RECORDS:
            raise ValueError('Invalid converted group')
        seen=set();normalized[group]=[]
        for row in records:
            key=resource_key(row['resource_hash'])
            if key in seen:raise ValueError('Duplicate converted resource')
            seen.add(key);final_ids[group].add(key)
            local=Path(row['pc_payload_path'])
            local=local.resolve()
            deps=row.get('dependencies')
            if not isinstance(deps,list):
                raise ValueError('Every changed resource needs explicit dependency declaration')
            item=dict(row,pc_payload_path=str(local))
            if 'runtime_dds_restored_only' in row and (
                group!='Textures' or type(row['runtime_dds_restored_only']) is not bool or
                not row.get('runtime_dds_path') or not row.get('runtime_dds_sha256')):
                raise ValueError('Restored-only alias requires an explicit texture source')
            if 'runtime_dds_path' in row or 'runtime_dds_sha256' in row:
                source=row.get('runtime_dds_path')
                digest=row.get('runtime_dds_sha256')
                if group!='Textures' or not isinstance(source,str) or not source or not isinstance(digest,str) or not re.fullmatch(r'[0-9a-f]{64}',digest):
                    raise ValueError('Runtime DDS aliases require a texture and explicit source SHA-256')
                item['runtime_dds_path']=str(Path(source).resolve())
            normalized[group].append(item)
    edge_count=0
    for group,records in normalized.items():
        for row in records:
            seen=set()
            for ref in row['dependencies']:
                target_group=ref['group'];target=resource_key(ref['resource_hash'])
                edge=(target_group,target)
                if edge in seen:raise ValueError('Duplicate dependency edge')
                seen.add(edge)
                if target not in final_ids.get(target_group,set()):
                    raise ValueError('Unresolved dependency '+target_group+':'+hex(target))
                edge_count+=1
    output.parent.mkdir(parents=True,exist_ok=True)
    # Stage separate validated groups, combine only their own index tables.
    # Existing builder preserves the original archive contents and directory.
    with tempfile.TemporaryDirectory(prefix='.hulk-world-',dir=output.parent) as tmp:
        root=Path(tmp);stage=root/'complete';stage.mkdir()
        data=stage/'Data';data.mkdir()
        final=dict(original);reports={}
        for group,records in sorted(normalized.items()):
            sub=root/(group+'.json')
            sub.write_text(json.dumps({'format':'HulkBridgePC-v1','platform':'PC_D3D9',
                'category':group,'records':records,'world_transaction':True}),encoding='utf-8')
            package=root/group
            name=CATEGORIES[group]
            reports[group]=build(base_index,pc_data/name,sub,package)
            rows=dict(parse_index((package/'index.ind').read_bytes()))
            if any(rows[k]!=original[k] for k in original if k!=group):
                raise ValueError('Unexpected change outside converted group')
            final[group]=rows[group]
            (package/'data'/name).replace(data/name)
        packed=pack_index(list(final.items()))
        if dict(parse_index(packed))!=final:
            raise ValueError('Combined PC index roundtrip mismatch')
        for group in normalized:
            arc=(data/CATEGORIES[group]).read_bytes()
            parse_arc_footer(arc,final[group])
            if any(off<4 or size<=0 or reserved or off+size>int.from_bytes(arc[:4],'little')
                   for off,size,reserved in final[group].values()):
                raise ValueError('Combined ARC/index extent mismatch')
        texture_aliases={'written':0,'original_written':0,'skipped':[]}
        if 'Textures' in normalized:
            name=CATEGORIES['Textures']
            texture_aliases=stage_runtime_texture_aliases(pc_data/name,original['Textures'],
                data/name,final['Textures'],normalized['Textures'],stage/'textures')
        (data/'index.ind').write_bytes(packed)
        # Explicit opt-in map for the multi-ARC ASI route; no original files overwritten.
        (stage/'HulkBridge.map').write_bytes(b'HULKBRIDGE-PC-world-v1\nindex.ind\n'+
            ''.join(CATEGORIES[group]+'\n' for group in sorted(normalized)).encode('ascii'))
        report={'format':'HulkBridgePC-world-v1','platform':'PC_D3D9',
                'groups':reports,'declared_dependency_edges':edge_count,
                'runtime_texture_aliases':texture_aliases,
                'index_sha256':hash256(packed),'declared_dependencies_resolved':True,
                'complete_engine_dependency_graph_verified':False,
                'live_game_verified':False,
                'installation_approved':False}
        (stage/'world_report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        if output.exists():raise ValueError('Output already exists')
        stage.rename(output)
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('pc-index','output-dir'):
        p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--manifest',type=Path,action='append',required=True,
                   help='repeat for each converted world manifest (with --pc-data)')
    mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument('--pc-archive',type=Path)
    mode.add_argument('--pc-data',type=Path,help='build a coherent multi-ARC PC candidate')
    a=p.parse_args()
    if a.pc_archive and len(a.manifest)!=1:
        p.error('multiple manifests require --pc-data')
    result=(build_world_package(a.pc_index,a.pc_data,a.manifest,a.output_dir)
            if a.pc_data else build(a.pc_index,a.pc_archive,a.manifest[0],a.output_dir))
    print(json.dumps(result,indent=2))
if __name__=='__main__':main()