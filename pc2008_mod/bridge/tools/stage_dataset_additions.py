"""Stage only Xbox-only datasets with witnessed native payloads for every entry.
Recover exact PC particle corpus from authenticated original embedded copies.
Direct payload closure does not establish transitive dependency or live parity.
"""
import argparse,collections,hashlib,json,mmap,struct,sys,tempfile,zlib
from pathlib import Path
from contextlib import ExitStack
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from pc_dataset_codec import decode,encode_pc
from merge_extended_texture_data import FILES,need,sha
from stage_pc_cube_textures import footer,convert
import build_hulk_pc_bridge as world

PC_INDEX='3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
PC_DATASETS='c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3'
XB_INDEX='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
XB_DATASETS='4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede'
TARGET_INDEX='ad66e0799477b52b1b9e66c1b83c825aff8c02f5baccbe3b4a1ef701e65e6ce4'
XB_TEXTURES='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
BC_REPORT='bafac289d3e93a8325129e9dcf960fedd4d51df3e74445f55903b4a0fee080f6'

def xindex(raw):
    need(sha(raw)==XB_INDEX and struct.unpack_from('>I',raw)[0]==52,'Xbox index identity')
    offsets=struct.unpack_from('>53I',raw,4);groups={}
    for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2]):
        name=raw[a:b].split(b'\0',1)[0].decode('ascii');n,=struct.unpack_from('>I',raw,b)
        need(c-b==4+16*n and name not in groups,'Xbox index layout')
        ids=struct.unpack_from('>%dI'%n,raw,b+4);groups[name]={k:struct.unpack_from('>III',raw,b+4+4*n+12*i) for i,k in enumerate(ids)}
    return groups

def record(raw,rows,key):
    o,n,r=rows[key];need(o>=4 and n>0 and not r and o+n<=len(raw),'resource extent');return raw[o:o+n]

def late_texture_payload(raw,key,x,streams):
    """Re-use the original format-specific converters, not a resource ID guess."""
    import xbox_texture_to_dds as codec
    import packed_bc_mips as packed
    import special_texture_mips as special
    from stage_pc_full_bc_textures import envelope
    need(len(raw)>=100 and raw[:4]==b'LFXT','late texture envelope')
    z=raw.find(b'\0',4,133);need(z>4,'late texture name')
    name=raw[4:z];need(codec.resource_hash(name)==key,'late texture owner')
    d=struct.unpack('>13I',raw[-52:])
    sk=codec.resource_hash(name+b'_STREAM')
    if d[9]>>26==5:
        need(sk not in x['TexStreams'],'unexpected cube stream')
        return convert(raw,key),'cube'
    if d[8] in (18,19,20) and d[9]>>26==0 and d[11] and sk not in x['TexStreams']:
        decoded,dds=packed.decode(raw,key)
        need(decoded==name,'packed texture owner')
        return envelope(name,raw[z+1],dds),'packed_bc'
    if d[8] in special.FORMATS:
        stream=record(streams,x['TexStreams'],sk) if sk in x['TexStreams'] else None
        decoded,_,payload=special.decode(raw,key,stream,sk if stream is not None else None)
        need(decoded==name,'special texture owner')
        return payload,'special'
    raise ValueError('unsupported late texture format: %08x' % key)


def build(pc_index,pc_datasets,xb_index,xb_datasets,xb_textures,bc_report,target,out,
          *,latest=False,xb_streams=None):
    target,out=Path(target).resolve(),Path(out).resolve();root=Path(__file__).resolve().parents[3]
    need(latest == (xb_streams is not None),'latest generation requires original TEXSTREA.ARC')
    inputs=[Path(p).resolve() for p in (pc_index,pc_datasets,xb_index,xb_datasets,xb_textures,bc_report,target)]
    if latest:inputs.append(Path(xb_streams).resolve())
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,*inputs)),'private new output required')
    pi=Path(pc_index).read_bytes();ci=(target/'Data/index.ind').read_bytes();br=Path(bc_report).read_bytes()
    target_index=TARGET_INDEX;files=dict(FILES)
    if latest:
        from merge_special_texture_data import MERGED_INDEX, DATASET_ARC
        from stage_pc_special_textures import FINAL_ARC, STREAMS
        target_index=MERGED_INDEX
        files.update(Textures=('TEXTURES.ARC',FINAL_ARC),Datasets=('DATASETS.ARC',DATASET_ARC))
    need(sha(pi)==PC_INDEX and sha(ci)==target_index and sha(br)==BC_REPORT,'source generation')
    base=dict(world.parse_index(pi));cg=world.parse_index(ci);final=dict(cg);x=xindex(Path(xb_index).read_bytes())
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        def mapped(path,pin):
            f=stack.enter_context(Path(path).open('rb'));m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ));need(sha(m)==pin,'archive digest mismatch: '+str(path));return m
        pc=mapped(pc_datasets,PC_DATASETS);xb=mapped(xb_datasets,XB_DATASETS);xt=mapped(xb_textures,XB_TEXTURES)
        streams=mapped(xb_streams,STREAMS) if latest else None
        native={g:mapped(target/'Data'/name,pin) for g,(name,pin) in files.items()}
        for g,m in native.items():
            if g=='Textures':footer(m,final[g])
            else:world.parse_arc_footer(m,final[g])
        stage=Path(tmp)/'candidate';stage.mkdir();bank=stage/'original_pc_particles';bank.mkdir();data=stage/'Data';data.mkdir()
        # SHA identities of actual embedded PC records, never guessed from IDs.
        known=collections.defaultdict(set);labels={};particles={}
        for k in base['Datasets']:
            _,groups=decode(record(pc,base['Datasets'],k),'<',base,k)
            for label,g,rr in groups:
                labels.setdefault(g,label)
                for rid,raw in rr:
                    known[g,rid].add(sha(raw))
                    if g=='PclEffects':
                        prev=particles.setdefault(rid,raw);need(prev==raw,'PC particle duplicate disagreement')
        need(set(particles)==set(base['PclEffects']) and len(particles)==310,'PC particle corpus coverage')
        particle_rows=[]
        for rid,raw in sorted(particles.items()):
            end=raw.find(b'\0',6,246);name=raw[6:end]
            need(raw[:6]==b'\x01\0\0\0\0\0' and end>6 and zlib.crc32(name.upper())==rid,'original PC particle name')
            (bank/f'{rid:08x}.bin').write_bytes(raw);particle_rows.append({'id':rid,'name':name.decode('ascii'),'bytes':len(raw),'sha256':sha(raw)})
        (bank/'manifest.json').write_text(json.dumps({'format':'HulkPC-original-embedded-particles-v1','records':particle_rows,'source_sha256':PC_DATASETS,'original_arc_footer_recovered':False},indent=2)+'\n',encoding='utf-8')
        # The staged BC report and exact Xbox cube conversion authorize
        # only the known texture source digest -> native digest pairs.
        translated={}
        for row in json.loads(br)['records']:
            k=row['id'];need(k in final['Textures'],'converted texture absent')
            translated[k]=(row['source_sha256'],row['native_sha256'])
        late_counts=collections.Counter()
        for k in sorted(final['Textures'].keys()-base['Textures'].keys()-translated.keys()):
            raw=record(xt,x['Textures'],k);dst=record(native['Textures'],final['Textures'],k)
            payload,kind=late_texture_payload(raw,k,x,streams) if latest else (convert(raw,k),'cube')
            need(payload==dst,'late native texture source identity: %08x' % k)
            translated[k]=(sha(raw),sha(dst));late_counts[kind]+=1
        if latest:
            need(late_counts=={'cube':9,'packed_bc':200,'special':25},'late texture witness coverage')
            need(len(final['Textures'])==7209 and len(final['Datasets'])==1003,'latest generation inventory')
        def resolve(g,k,raw):
            if k not in final[g]:return None,'missing_id'
            h=sha(raw)
            if g=='Textures' and k in translated and h==translated[k][0]:
                dst=record(native[g],final[g],k);need(sha(dst)==translated[k][1],'native texture digest');return dst,'native_texture'
            if g in native:
                dst=record(native[g],final[g],k)
                if raw==dst:return dst,'exact_native_bytes'
            if final[g].get(k)==base[g].get(k) and h in known[g,k]:return raw,'exact_pc_embedded_bytes'
            return None,'no_native_payload_witness'
        reasons=collections.Counter();counts=collections.Counter();accepted={};audit=[]
        for k in sorted(x['Datasets'].keys()-base['Datasets'].keys()):
            counts['examined']+=1
            if latest and k in final['Datasets']:
                counts['already_staged']+=1
                decode(record(native['Datasets'],final['Datasets'],k),'<',final,k)
                continue
            name,gs=decode(record(xb,x['Datasets'],k),'>',x,k);issues=collections.Counter();converted=[];resolved=collections.Counter()
            for label,g,rr in gs:
                dest=[]
                for rid,raw in rr:
                    dst,why=resolve(g,rid,raw)
                    if dst is None:issues[g+':'+why]+=1
                    else:dest.append((rid,dst));resolved[why]+=1
                converted.append((labels.get(g,label),g,dest))
            counts['all_ids_present']+=not any(k.endswith(':missing_id') for k in issues)
            if issues:reasons.update(issues)
            else:
                payload=encode_pc(name,converted);need(decode(payload,'<',final,k)==(name,converted),'native dataset roundtrip');accepted[k]=(name,payload);counts['accepted']+=1;counts['accepted_nonempty']+=any(rr for _,_,rr in converted)
            audit.append({'id':k,'name':name.decode('ascii'),'accepted':not issues,'unresolved':dict(issues),'resolved':dict(resolved)})
        need(counts['examined']==191,'new dataset corpus coverage')
        if latest:need(len(base['Datasets'])==995 and counts['already_staged']==8,
                       'previous dataset additions coverage')
        current=native['Datasets'];rows=dict(final['Datasets']);end,names=world.parse_arc_footer(current,rows)
        with (data/'DATASETS.ARC').open('w+b') as w:
            for at in range(0,end,8<<20):w.write(current[at:min(end,at+(8<<20))])
            for k,(name,payload) in sorted(accepted.items()):rows[k]=(w.tell(),len(payload),0);names[k]=(name,b'\0'*8);w.write(payload)
            directory=w.tell();w.write(world.pack_arc_footer(rows,names,directory));w.seek(0);w.write(struct.pack('<I',directory))
        with (data/'DATASETS.ARC').open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
            world.parse_arc_footer(m,rows);need(all(m[at:min(end,at+(8<<20))]==current[at:min(end,at+(8<<20))] for at in range(4,end,8<<20)),'original dataset data changed')
            for k,(_,payload) in accepted.items():need(record(m,rows,k)==payload,'native dataset payload drift')
            digest=sha(m)
        groups=[(g,rows if g=='Datasets' else rr) for g,rr in cg];idx=world.pack_index(groups);need(world.parse_index(idx)==groups,'new dataset index roundtrip');(data/'index.ind').write_bytes(idx)
        report={'format':'HulkPC-dataset-additions-candidate-v1','counts':dict(counts),'unresolved':dict(reasons),'pc_particle_records_recovered':len(particles),'files':{'DATASETS.ARC':digest,'index.ind':sha(idx)},'transitive_dependencies_verified':False,'runtime_verified':False,'installation_approved':False,'datasets':audit}
        if latest:
            report.update(format='HulkPC-late-dataset-additions-candidate-v1',
                          source_index_sha256=target_index,late_texture_witnesses=dict(late_counts),
                          total_datasets=len(rows))
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in report.items() if k!='datasets'}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-datasets','xb-index','xb-datasets','xb-textures','bc-report','target','out'):p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--latest',action='store_true',help='extend pinned seven-archive generation')
    p.add_argument('--xb-streams',type=Path,help='authenticated original Xbox texture streams')
    a=p.parse_args();print(json.dumps(build(a.pc_index,a.pc_datasets,a.xb_index,a.xb_datasets,a.xb_textures,a.bc_report,a.target,a.out,latest=a.latest,xb_streams=a.xb_streams),indent=2))
