"""Stage non-UI uncompressed native textures into the pinned packed BC ARC."""
import argparse,collections,json,mmap,struct,tempfile
from pathlib import Path
from contextlib import ExitStack
import build_hulk_pc_bridge as world
import xbox_texture_to_dds as codec
import special_texture_mips as special
from stage_pc_cube_textures import footer,verify_extended,need,sha,LIMIT
from stage_pc_packed_bc_textures import FINAL_ARC as BASE_ARC,FINAL_INDEX as BASE_INDEX,XB_ARC

STREAMS='4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229'
FINAL_ARC='a58626cd2d625592e2bb7f476d267b235454a0a9469016b2563f24fc0e925071'
FINAL_INDEX='3e8588bcd6f78e52ba5943ca287a622da8b878f27b331ce3afba03bb370c8c09'
EXCLUDED={'ui_feat_open_icons_da','ui_feat_closed_icons_da','ui_cursor_static_da',
          'ui_loadingscreen_background_d','ui_loadingscreen_logo_da','ui_minimap_healthrage_fill_da',
          'ui_missionloadscreen_armyradiotransmission01_greenlight_da'}

def build(xb_index,xb_arc,streams,base,out):
    base,out=Path(base).resolve(),Path(out).resolve();root=Path(__file__).resolve().parents[3]
    inputs=tuple(Path(p).resolve() for p in (xb_index,xb_arc,streams,base))
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,*inputs)),'private new output required')
    bi=(base/'Data/index.ind').read_bytes();need(sha(bi)==BASE_INDEX,'index identity')
    groups=world.parse_index(bi);rows=dict(dict(groups)['Textures']);x=codec.read_index(Path(xb_index),'usa')
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        def mapped(path,pin):
            f=stack.enter_context(Path(path).open('rb'));m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ));need(sha(m)==pin,'source archive identity');return m
        xb=mapped(xb_arc,XB_ARC);st=mapped(streams,STREAMS);src=mapped(base/'Data/TEXTURES.ARC',BASE_ARC)
        counts=collections.Counter();decisions=collections.Counter();additions={};report=[];excluded=set()
        for key,(o,n,r) in x['Textures'].items():
            need(not r and o>=4 and n>=52 and o+n<=len(xb),'Xbox texture extent')
            raw=xb[o:o+n];d=struct.unpack('>13I',raw[-52:])
            if d[8] not in special.FORMATS:continue
            z=raw.find(b'\0',4,133);need(z>4,'Xbox name');name=raw[4:z];sk=codec.resource_hash(name+b'_STREAM');stream=None
            if sk in x['TexStreams']:
                a,b,r=x['TexStreams'][sk];need(not r and a>=4 and b>=56 and a+b<=len(st),'stream extent');stream=st[a:a+b]
            try:
                name,fmt,payload=special.decode(raw,key,stream,sk if stream is not None else None)
            except ValueError as exc:
                need(name.decode('ascii') in EXCLUDED and str(exc)=='special fetch','unexpected special format rejection')
                excluded.add(name.decode('ascii'));continue
            counts[fmt]+=1
            if key in rows:decisions['existing_preserved']+=1;continue
            if name.lower().startswith((b'ui_',b'hud_',b'frontend_',b'system_',b'font')):decisions['platform_ui_excluded']+=1;continue
            additions[key]=(name,payload);decisions['new']+=1
            report.append({'id':key,'name':name.decode(),'format':fmt,'source_sha256':sha(raw),'stream_sha256':sha(stream) if stream is not None else None,'native_sha256':sha(payload)})
        need(counts=={6:37,29:16,2:1} and decisions=={'new':25,'existing_preserved':18,'platform_ui_excluded':11} and excluded==EXCLUDED,'special corpus drift')
        end,names=footer(src,rows);old_rows=dict(rows)
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True);target=data/'TEXTURES.ARC'
        with target.open('w+b') as w:
            for at in range(0,end,8<<20):w.write(src[at:min(at+(8<<20),end)])
            for key,(name,payload) in sorted(additions.items()):
                rows[key]=(w.tell(),len(payload),0);w.write(payload);names[key]=(name,b'\0'*8)
            directory=w.tell();tail=world.pack_arc_footer(rows,names,directory);need(directory+len(tail)<=LIMIT,'archive bound');w.write(tail);w.seek(0);w.write(struct.pack('<I',directory))
        with target.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as check:
            verify_extended(check,rows,names,directory)
            need(all(check[at:min(at+(8<<20),end)]==src[at:min(at+(8<<20),end)] for at in range(4,end,8<<20)) and all(rows[k]==v for k,v in old_rows.items()),'existing texture data changed')
            for key,(_,payload) in additions.items():
                o,n,_=rows[key];need(check[o:o+n]==payload,'packed payload drift')
            digest=sha(check);size=len(check)
        groups=[(g,rows if g=='Textures' else r) for g,r in groups];idx=world.pack_index(groups)
        need(digest==FINAL_ARC and sha(idx)==FINAL_INDEX and world.parse_index(idx)==groups,'final candidate identity')
        (data/'index.ind').write_bytes(idx)
        result={'format':'HulkPC-special-textures-v1','counts':dict(counts),'decisions':dict(decisions),'excluded_fetch':sorted(excluded),'total_ids':len(rows),'bytes':size,'files':{'TEXTURES.ARC':digest,'index.ind':sha(idx)},'runtime_verified':False,'installation_approved':False,'records':report}
        (stage/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in result.items() if k!='records'}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('xb-index','xb-arc','streams','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(build(a.xb_index,a.xb_arc,a.streams,a.base,a.out),indent=2))
