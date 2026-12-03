"""Convert the eleven original standalone BC3 cubemaps against PC witness.
Only absent IDs are appended. Existing PC cubemap and 2D fallback are retained.
"""
import argparse,hashlib,json,struct,math,zlib,mmap,tempfile
from pathlib import Path
from contextlib import ExitStack
import build_hulk_pc_bridge as world
import xbox_texture_to_dds as codec
from pack_native_texture_archive import need,sha,verify_extended,LIMIT

PC_INDEX='3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
PC_ARC='a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c'
XB_ARC='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
BASE_INDEX='f28b5666be7621f96410540bbe4ba04504853dedbd760a2665d2949fc3f8e45a'
BASE_ARC='fd4aa80f4ddc9700e72860b3a7f8f75e57ce87194c83a138e2f39037a7f97120'
WITNESS=0x252b5a1c

def convert(raw,key):
    need(raw.startswith(b'LFXT') and 100<=len(raw)<=2<<20,'cube extent')
    end=raw.find(b'\0',4,133);need(end>4,'cube name');name=raw[4:end];b=end+1
    need(zlib.crc32(name.upper())==key and all(33<=c<=126 and c not in (47,92) for c in name),'cube name identity')
    d=struct.unpack('>13I',raw[-52:]);kind,w,h,metric,count,size,flag,outer,inner=struct.unpack_from('>B2If2IB2I',raw,b)
    need(d[:7]==(3,1,0,0,0,0xffff0000,0xffff0000) and d[8]==20 and d[10:]==(0xd10,0,0xe00) and d[9]>>26==5,'cube descriptor')
    need(w==h and w in (32,64,128,256) and (w,h)==((d[9]&8191)+1,((d[9]>>13)&8191)+1) and kind in (0,1) and metric==float(w) and count==1 and flag==0,'cube dimensions')
    pitch=((w+3)//4+31)&~31;face_size=pitch*pitch*16
    need(d[7]&3==2 and d[7]>>31 and ((d[7]>>22)&511)*32==pitch*4 and size==face_size*6 and outer==size+56 and inner==size+52 and b+30+size+52==len(raw),'cube allocation')
    faces=[]
    for face in range(6):
        block=raw[b+30+face*face_size:b+30+(face+1)*face_size];faces.append(codec.untile(block,w,h,16))
    pixel=b''.join(faces);extent=((w+3)//4)**2*16;need(len(pixel)==6*extent,'cube linear extent')
    # Exact original PC witness flags, face order and per-face extent.
    header=[124,0x81007,h,w,0,0,1]+[0]*11+[32,4,0x35545844,0,0,0,0,0]+[0x1008,0xfe00,0,0,0]
    dds=b'DDS '+struct.pack('<31I',*header)+pixel
    return b'TXFL'+name+b'\0'+struct.pack('<B2If2IBI',kind,w,h,float(w),1,extent,0,len(dds))+dds

def footer(raw,rows):
    directory,=struct.unpack_from('<I',raw);at=directory+4;names={}
    need(struct.unpack_from('<I',raw,directory)[0]==len(rows),'directory count')
    for key,row in sorted(rows.items()):
        need(struct.unpack_from('<III',raw,at)==(key,*row[:2]),'directory row');at+=12
        end=raw.find(b'\0',at,min(len(raw),at+240));need(end>at and end+9<=len(raw),'directory name');names[key]=(raw[at:end],raw[end+1:end+9]);at=end+9
    verify_extended(raw,rows,names,directory);return directory,names

def build(pc_index,pc_arc,xb_index,xb_arc,base,out):
    base,out=Path(base).resolve(),Path(out).resolve();root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (base,root)),'private new output required')
    pi=Path(pc_index).read_bytes();bi=(base/'Data/index.ind').read_bytes();need(sha(pi)==PC_INDEX and sha(bi)==BASE_INDEX,'index identity')
    pr=dict(world.parse_index(pi))['Textures'];groups=world.parse_index(bi);rows=dict(dict(groups)['Textures']);x=codec.read_index(Path(xb_index),'usa')['Textures']
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        def mapped(path,pin):
            f=stack.enter_context(Path(path).open('rb'));m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ));need(sha(m)==pin,'source archive identity');return m
        p=mapped(pc_arc,PC_ARC);xb=mapped(xb_arc,XB_ARC);src=mapped(base/'Data/TEXTURES.ARC',BASE_ARC)
        converted={}
        for key,(o,n,r) in x.items():
            need(not r and 4<=o and n>=52 and o+n<=len(xb),'source extent')
            shape,=struct.unpack_from('>I',xb,o+n-16)
            if shape>>26!=5:continue
            converted[key]=convert(xb[o:o+n],key)
        need(len(converted)==11,'cube corpus count')
        o,n,_=pr[WITNESS];need(converted[WITNESS]==p[o:o+n],'PC cube witness not bit-identical')
        new=converted.keys()-rows.keys();need(len(new)==9,'cube additions count')
        end,names=footer(src,rows);old_rows=dict(rows)
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True);target=data/'TEXTURES.ARC'
        with target.open('w+b') as w:
            for at in range(0,end,8<<20):w.write(src[at:min(at+(8<<20),end)])
            for key in sorted(new):
                raw=converted[key];name=raw[4:raw.index(0,4)];rows[key]=(w.tell(),len(raw),0);w.write(raw);names[key]=(name,b'\0'*8)
            directory=w.tell();tail=world.pack_arc_footer(rows,names,directory);need(directory+len(tail)<=LIMIT,'extended cube ARC bound');w.write(tail);w.seek(0);w.write(struct.pack('<I',directory))
        with target.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as check:
            verify_extended(check,rows,names,directory)
            need(all(check[at:min(at+(8<<20),end)]==src[at:min(at+(8<<20),end)] for at in range(4,end,8<<20)) and all(rows[k]==v for k,v in old_rows.items()),'existing texture data changed')
            for key in new:
                o,n,_=rows[key];need(check[o:o+n]==converted[key],'cube packed payload')
            digest=sha(check);size=len(check)
        groups=[(g,rows if g=='Textures' else r) for g,r in groups];idx=world.pack_index(groups);need(world.parse_index(idx)==groups,'cube index roundtrip');(data/'index.ind').write_bytes(idx)
        report={'format':'HulkPC-extended-texture-cube-candidate-v1','cubes_converted':11,'pc_witness_bit_identical':True,'added':9,'shared_preserved':2,'total_ids':len(rows),'bytes':size,'files':{'TEXTURES.ARC':digest,'index.ind':sha(idx)},'runtime_verified':False,'installation_approved':False}
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-arc','xb-index','xb-arc','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(build(a.pc_index,a.pc_arc,a.xb_index,a.xb_arc,a.base,a.out),indent=2))
