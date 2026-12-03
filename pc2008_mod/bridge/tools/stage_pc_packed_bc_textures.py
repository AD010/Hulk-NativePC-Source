"""Append proven packed-mip BC textures to the previous cube generation.
Preserve original PC resources, exclude platform UI, verify exact source pins.
"""
import argparse,hashlib,json,mmap,math,struct,tempfile
from pathlib import Path
from contextlib import ExitStack
import build_hulk_pc_bridge as world
import xbox_texture_to_dds as codec
import packed_bc_mips as packed
from stage_pc_cube_textures import footer,verify_extended,need,sha,LIMIT

PC_INDEX='3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
PC_ARC='a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c'
XB_ARC='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
BASE_INDEX='bc2cfdcb43304ec765c9bd7a70c47c9058dd401afa315ea1e4cae0b58b9114c2'
BASE_ARC='ea89f80286b927fbd48efa154fbf258b369d2d37819b9d13d31f6f9f984bfc4b'
FINAL_INDEX='8a0c4d6a33c0386a5ed94bccc359aad275cbecc9bc23961ea39c9488c64b30de'
FINAL_ARC='1e5e1397b26de47ed657216668313a066b76524c694b5d8a8111c8a7e23bf85a'

def build(pc_index,pc_arc,xb_index,xb_arc,base,out):
    base,out=Path(base).resolve(),Path(out).resolve();root=Path(__file__).resolve().parents[3]
    inputs=tuple(Path(p).resolve() for p in (pc_index,pc_arc,xb_index,xb_arc,base))
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,*inputs)),'private new output required')
    pi=Path(pc_index).read_bytes();bi=(base/'Data/index.ind').read_bytes();need(sha(pi)==PC_INDEX and sha(bi)==BASE_INDEX,'index identity')
    pr=dict(world.parse_index(pi))['Textures'];groups=world.parse_index(bi);rows=dict(dict(groups)['Textures']);x=codec.read_index(Path(xb_index),'usa')
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        def mapped(path,pin):
            f=stack.enter_context(Path(path).open('rb'));m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ));need(sha(m)==pin,'source archive identity');return m
        pc=mapped(pc_arc,PC_ARC);xb=mapped(xb_arc,XB_ARC);src=mapped(base/'Data/TEXTURES.ARC',BASE_ARC)
        counts=dict(converted=0,new=0,shared=0,existing_preserved=0,witness_shape=0,witness_identical=0,platform_ui_excluded=0)
        additions={};report=[]
        for key,(o,n,r) in x['Textures'].items():
            need(not r and o>=4 and n>=52 and o+n<=len(xb),'Xbox record extent')
            raw=xb[o:o+n];d=struct.unpack('>13I',raw[-52:]);z=raw.find(b'\0',4,133)
            need(z>4,'Xbox texture name');name=raw[4:z]
            if d[8] not in (18,19,20) or d[9]>>26 or not d[11] or codec.resource_hash(name+b'_STREAM') in x['TexStreams']:continue
            name,dds=packed.decode(raw,key)
            v=struct.unpack_from('<31I',dds,4);w,h,N,F=v[3],v[2],v[6],v[20];b=8 if F==0x31545844 else 16
            sizes=[((max(1,w>>i)+3)//4)*((max(1,h>>i)+3)//4)*b for i in range(N)]
            need(len(dds)==128+sum(sizes),'native mip extent')
            payload=b'TXFL'+name+b'\0'+struct.pack('<B2IfI',raw[z+1],w,h,math.sqrt(w*h),N)+struct.pack('<%dI'%N,*sizes)+struct.pack('<BI',0,len(dds))+dds
            counts['converted']+=1
            if key in pr:
                counts['shared']+=1;o2,n2,_=pr[key];orig=pc[o2:o2+n2];at=orig.find(b'DDS ');old=struct.unpack_from('<31I',orig,at+4) if at>=0 else None
                if old and old[3]==w and old[2]==h and old[20]==F and old[27]==0:
                    counts['witness_shape']+=1
                    if orig[at+128:]==dds[128:]:counts['witness_identical']+=1
            if key in rows:counts['existing_preserved']+=1;continue
            if name.lower().startswith((b'ui_',b'hud_',b'frontend_',b'system_',b'font')):counts['platform_ui_excluded']+=1;continue
            additions[key]=(name,payload);counts['new']+=1;report.append({'id':key,'name':name.decode('ascii'),'source_sha256':sha(raw),'native_sha256':sha(payload)})
        need(counts==dict(converted=267,new=200,shared=65,existing_preserved=65,witness_shape=22,witness_identical=20,platform_ui_excluded=2),'packed BC corpus drift')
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
        result={'format':'HulkPC-packed-mip-textures-v1','counts':counts,'total_ids':len(rows),'bytes':size,'files':{'TEXTURES.ARC':digest,'index.ind':sha(idx)},'runtime_verified':False,'installation_approved':False,'records':report}
        (stage/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in result.items() if k!='records'}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-arc','xb-index','xb-arc','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(build(a.pc_index,a.pc_arc,a.xb_index,a.xb_arc,a.base,a.out),indent=2))
