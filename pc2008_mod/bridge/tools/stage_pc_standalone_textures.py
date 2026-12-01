"""Import missing USA standalone BC textures using exact original PC templates.

Only original Xbox records with no stream dependency and an unambiguous
same-size native PC TXFL/DDS envelope are eligible. The world packer repeats
conversion from authenticated archives before accepting a new resource ID.
No material binding or live-game approval is implied by an imported texture.
"""
import hashlib
import json
import math
import struct
import tempfile
from contextlib import contextmanager
from pathlib import Path

import build_texture_cache as cache
import xbox_texture_to_dds as codec

PC_ARC_SHA='a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c'
XB_ARC_SHA='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
SOURCE_KIND='usa-standalone-bc-v1'
SOURCE_FIELDS=('source_kind','source_xbox_index_path','source_xbox_arc_path')


def sha(data):
    return hashlib.sha256(data).hexdigest()


def templates(pc_arc,entries):
    codec.require(sha(pc_arc)==PC_ARC_SHA,'wrong original PC texture archive')
    found={};ambiguous=set()
    for key,(off,size,reserved) in entries.items():
        codec.require(not reserved and 4<=off and 0<size<=codec.LIMIT and off+size<=len(pc_arc),
                      'invalid original PC texture extent')
        raw=pc_arc[off:off+size]
        try:
            name,dds=cache.pc_dds(raw,key)
        except (ValueError,struct.error,UnicodeError):
            continue
        w,h,m,fmt=cache.dds_info(dds)
        base=5+len(name);at=len(raw)-len(dds)
        if m!=1 or at-base!=26 or fmt not in (0x31545844,0x35545844):
            continue
        kind,width,height,metric,count,extent,flag,length=struct.unpack_from('<B2If2IBI',raw,base)
        if (kind!=1 or (width,height)!=(w,h) or count!=1 or flag!=0 or
            extent!=len(dds)-128 or length!=len(dds) or
            not math.isclose(metric,math.sqrt(w*h),rel_tol=2e-5,abs_tol=.01)):
            continue
        shape=w,h,m,fmt
        header=raw[base:at+128]
        if shape in found and found[shape]!=header:
            ambiguous.add(shape)
        found[shape]=header
    return {shape:header for shape,header in found.items() if shape not in ambiguous}


@contextmanager
def original_source(index,arc):
    groups=codec.read_index(index,'usa')
    with codec.ArchiveReader(arc,groups['Textures']) as reader:
        # Hash the same opened descriptor used for all subsequent indexed
        # reads. Authenticity does not depend on the manifest's own digest.
        reader.file.seek(0);digest=hashlib.sha256()
        for chunk in iter(lambda:reader.file.read(1<<20),b''):
            digest.update(chunk)
        codec.require(digest.hexdigest()==XB_ARC_SHA,'wrong original USA texture archive')
        yield reader,groups.get('TexStreams',{})


def convert(raw,key,stream_entries,headers):
    end=raw.find(b'\0',4,133)
    codec.require(end>4 and raw[:4]==b'LFXT','invalid original texture name')
    name=raw[4:end]
    codec.require(not name.lower().startswith((b'ui',b'hud',b'frontend',b'system',b'font')),
                  'platform-specific texture excluded')
    codec.require(codec.resource_hash(name+b'_STREAM') not in stream_entries,
                  'original texture requires external stream')
    fmt,w,h=codec.descriptor(raw)
    shape=(w,h,1,{0x12:0x31545844,0x14:0x35545844}.get(fmt))
    codec.require(shape in headers,'no unambiguous original PC standalone envelope')
    original,dds=codec.decode(raw,key)
    codec.require(original==name and cache.dds_info(dds)==shape,'decoded texture identity differs')
    result=b'TXFL'+name+b'\0'+headers[shape]+dds[128:]
    converted_name,converted=cache.pc_dds(result,key)
    codec.require(converted_name==name and cache.dds_info(converted)==shape and
                  converted[128:]==dds[128:],'PC texture envelope verification failed')
    return result


def verify_batch(pc_arc,entries,records,manifest_dir):
    """Return independently reconstructed payload digests, one source family."""
    if not records:
        return {}
    from build_hulk_pc_bridge import resource_key
    paths=set();keys=set()
    for row in records:
        key=resource_key(row['resource_hash'])
        codec.require(row.get('source_kind')==SOURCE_KIND and key not in entries and key not in keys and
                      'runtime_dds_path' not in row and 'runtime_dds_sha256' not in row,
                      'invalid extra standalone texture request')
        keys.add(key)
        fields=[row.get(field) for field in SOURCE_FIELDS[1:]]
        codec.require(all(isinstance(v,str) and v for v in fields),'missing original source paths')
        paths.add(tuple((manifest_dir/Path(v)).resolve() for v in fields))
    codec.require(len(paths)==1,'extra standalone textures must use one original USA source')
    index,arc=next(iter(paths));headers=templates(pc_arc,entries)
    with original_source(index,arc) as (reader,streams):
        return {key:sha(convert(reader.read(key),key,streams,headers)) for key in sorted(keys)}


def stage(pc_index,pc_arc,xb_index,xb_arc,region,out):
    codec.require(region=='usa','standalone importer requires verified USA source')
    entries=cache.pc_textures(pc_index)
    codec.require(pc_arc.stat().st_size==131721440,'wrong original PC texture archive size')
    headers=templates(pc_arc.read_bytes(),entries)
    codec.require(not out.exists(),'output exists')
    out.parent.mkdir(parents=True,exist_ok=True)
    with original_source(xb_index,xb_arc) as (reader,streams), \
         tempfile.TemporaryDirectory(prefix='.pc-extra-textures-',dir=out.parent) as temp:
        root=Path(temp)/'complete';root.mkdir();rows=[];skipped={}
        for key in reader.keys_in_file_order():
            if key in entries:
                continue
            raw=reader.read(key)
            try:
                payload=convert(raw,key,streams,headers)
            except (ValueError,struct.error,UnicodeError) as exc:
                reason=str(exc);skipped[reason]=skipped.get(reason,0)+1
                continue
            name=f'{key:08x}.txfl'
            (root/name).write_bytes(payload)
            rows.append({'resource_hash':key,'pc_payload_path':name,'sha256':sha(payload),
                         'dependencies':[],'source_kind':SOURCE_KIND,
                         'source_xbox_index_path':str(xb_index.resolve()),
                         'source_xbox_arc_path':str(xb_arc.resolve())})
        codec.require(bool(rows),'no extra standalone texture records')
        (root/'world.json').write_text(json.dumps({'format':'HulkBridgePC-world-v1',
            'platform':'PC_D3D9','groups':{'Textures':rows},'candidate_only':True,
            'live_game_verified':False},indent=2)+'\n',encoding='utf-8')
        (root/'stage_report.json').write_text(json.dumps({'converted':len(rows),'skipped':skipped,
            'live_game_verified':False},indent=2)+'\n',encoding='utf-8')
        codec.require(not out.exists(),'output exists');root.rename(out)
    return out/'world.json'
