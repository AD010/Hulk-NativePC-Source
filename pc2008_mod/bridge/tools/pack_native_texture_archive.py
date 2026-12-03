"""Pack authenticated native BC TXFL records into a private PC archive.
This extended archive has not been exercised by the original Windows loader.
No game directory writes or install approval.
"""
import argparse
from pathlib import Path
import hashlib,json,mmap,struct,tempfile,zlib
import build_hulk_pc_bridge as world

BASE_INDEX='2c521a03d85828f761f66d1ac2692e33f7c569d96f508a754af78c07382d9a29'
BASE_ARC='aba41942064bd82b1fa50d9d2f881ebb4fa2ee7763ec1e77c4040aff773708e9'
REPORT='bafac289d3e93a8325129e9dcf960fedd4d51df3e74445f55903b4a0fee080f6'
LIMIT=0x7fffffe0

def need(ok,msg):
    if not ok:raise ValueError(msg)

def sha(data):return hashlib.sha256(data).hexdigest()

def validate_txfl(raw,row):
    name=row['name'].encode('ascii');key=row['id'];need(raw.startswith(b'TXFL'+name+b'\0') and zlib.crc32(name.upper())==key,'TXFL identity')
    at=5+len(name);kind,w,h,metric,n=struct.unpack_from('<B2IfI',raw,at)
    need(kind in (0,1) and (w,h,n)==(row['width'],row['height'],row['mips']) and 0<w<=8192 and 0<h<=8192 and 1<=n<=max(w,h).bit_length(),'TXFL shape')
    fmt=row['format'];need(fmt in (0x31545844,0x33545844,0x35545844),'DDS format');b=8 if fmt==0x31545844 else 16
    sizes=tuple(((max(1,w>>i)+3)//4)*((max(1,h>>i)+3)//4)*b for i in range(n))
    need(struct.unpack_from('<%dI'%n,raw,at+17)==sizes,'TXFL mip sizes')
    flag,length=struct.unpack_from('<BI',raw,at+17+4*n);d=at+22+4*n
    need(flag==0 and length==128+sum(sizes) and len(raw)==d+length and raw[d:d+4]==b'DDS ','TXFL data extent')
    header=struct.unpack_from('<31I',raw,d+4)
    need(header[0]==124 and (header[3],header[2],header[6])==(w,h,n) and header[18:21]==(32,4,fmt) and header[27]==0,'DDS identity')
    need(sha(raw)==row['native_sha256'],'TXFL native digest')

def verify_extended(raw,rows,names,directory):
    need(4<=directory<len(raw)<=LIMIT and len(raw)%32==0 and struct.unpack_from('<I',raw)[0]==directory,'extended ARC extent')
    last=4
    for o,n,r in sorted(rows.values()):
        need(not r and n>0 and last<=o and o+n<=directory,'extended ARC overlap');last=o+n
    need(last==directory,'extended ARC indexed end')
    need(raw[directory:]==world.pack_arc_footer(rows,names,directory),'extended ARC directory mismatch')

def build(candidate,out):
    candidate,out=Path(candidate).resolve(),Path(out).resolve();root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (candidate,root)),'private new output required')
    index=(candidate/'Data/index.ind').read_bytes();report=(candidate/'report.json').read_bytes()
    need(sha(index)==BASE_INDEX and sha(report)==REPORT,'source generation mismatch')
    groups=world.parse_index(index);base=dict(groups)['Textures'];rows=dict(base)
    entries=[r for r in json.loads(report)['records'] if r['status']=='new_candidate']
    need(len(entries)==5610 and len({r['id'] for r in entries})==5610 and not base.keys()&{r['id'] for r in entries},'new texture inventory')
    expected={f"{r['id']:08x}.txfl" for r in entries};folder=candidate/'new_textures'
    need({p.name for p in folder.iterdir()}==expected,'new texture file set')
    out.parent.mkdir(parents=True,exist_ok=True)
    with (candidate/'Data/TEXTURES.ARC').open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as src,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        need(sha(src)==BASE_ARC,'base texture archive identity');end,names=world.parse_arc_footer(src,base)
        need(src[end:]==world.pack_arc_footer(base,names,end),'base directory roundtrip')
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True);target=data/'TEXTURES.ARC'
        with target.open('w+b') as w:
            w.write(src[:end])
            for row in sorted(entries,key=lambda x:x['id']):
                key=row['id'];p=folder/f'{key:08x}.txfl';need(p.is_file() and not p.is_symlink() and 0<p.stat().st_size<=64<<20,'native record extent')
                raw=p.read_bytes();validate_txfl(raw,row);need(w.tell()+len(raw)<LIMIT,'extended ARC bound')
                rows[key]=(w.tell(),len(raw),0);names[key]=(row['name'].encode('ascii'),b'\0'*8);w.write(raw)
            directory=w.tell();footer=world.pack_arc_footer(rows,names,directory);need(directory+len(footer)<=LIMIT,'extended ARC footer bound');w.write(footer);w.seek(0);w.write(struct.pack('<I',directory))
        with target.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as check:
            verify_extended(check,rows,names,directory);need(check[4:end]==src[4:end] and all(rows[k]==v for k,v in base.items()),'existing PC resource changed')
            for row in entries:
                o,n,_=rows[row['id']];validate_txfl(check[o:o+n],row)
            digest=sha(check);size=len(check)
        groups=[(g,rows if g=='Textures' else r) for g,r in groups];idx=world.pack_index(groups);need(world.parse_index(idx)==groups,'extended texture index roundtrip');(data/'index.ind').write_bytes(idx)
        result={'format':'HulkPC-extended-texture-archive-candidate-v1','original_ids':len(base),'added':len(entries),'total_ids':len(rows),'bytes':size,'files':{'TEXTURES.ARC':digest,'index.ind':sha(idx)},'original_loader_limit_verified':False,'material_dependencies_verified':False,'runtime_verified':False,'installation_approved':False}
        (stage/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--candidate',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();print(json.dumps(build(a.candidate,a.out),indent=2))
