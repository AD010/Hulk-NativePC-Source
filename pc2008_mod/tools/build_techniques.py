#!/usr/bin/env python3
"""Original PC/USA technique identities, not render-state equivalence.
All original inputs are pinned; the private output contains metadata only.
"""
import argparse, hashlib, json, re, struct, zlib
from collections import Counter
from pathlib import Path
PINS={
 'pc_index':'3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
 'xb_index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
 'pc_effects':'6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396',
 'xb_effects':'c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd',
 'runs':'d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92',
 'exe':'6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233',
 'owners':'ae17c6e427a7618692154d5ff01fbe70ce1867af926b1956d6088a25de5059a4',
}
def require(ok,why):
    if not ok: raise ValueError(why)
def sha(b): return hashlib.sha256(b).hexdigest()
def string(b,pos,limit=64):
    z=b.find(b'\0',pos,min(len(b),pos+limit));require(z>pos,'name extent')
    n=b[pos:z];require(all(32<=v<127 for v in n),'name encoding');return n,z+1

def index_rows(raw,e):
    offsets=struct.unpack_from(e+'53I',raw,4)
    for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2]):
        if raw[a:b].split(b'\0')[0]!=b'ShaderEffects':continue
        n,=struct.unpack_from(e+'I',raw,b);require(b+4+n*16<=c,'index extent')
        keys=struct.unpack_from(e+f'{n}I',raw,b+4)
        require(tuple(sorted(set(keys)))==keys,'index keys')
        return {k:struct.unpack_from(e+'III',raw,b+4+4*n+12*i) for i,k in enumerate(keys)}
    raise ValueError('missing ShaderEffects')

def archive(raw,rows,e):
    end,=struct.unpack_from('<I',raw);require(4<=end<len(raw) and len(raw)%32==0,'archive extent')
    n,=struct.unpack_from(e+'I',raw,end);require(n==len(rows),'archive count')
    previous=4
    for o,s,z in sorted(rows.values()):
        require(not z and s>0 and previous<=o and o+s<=end,'archive overlap');previous=o+s
    require(previous==end,'archive data end')
    p=end+4;out={}
    for key,(o,s,z) in rows.items():
        require(struct.unpack_from(e+'III',raw,p)==(key,o,s),'archive index mismatch');p+=12
        name,p=string(raw,p,240);p+=8 if e=='<' else 12
        require(p<=len(raw),'footer extent');out[key]=raw[o:o+s]
    require(0<=len(raw)-p<32 and not any(raw[p:]),'footer padding')
    return out

def effect(raw,key,e):
    name,p=string(raw,0);require(zlib.crc32(name.upper())==key,'effect CRC')
    h=struct.unpack_from(e+'6B4H',raw,p);p+=14
    require(h[0]==h[1]==h[2]==h[5] and h[3]==3,'effect header')
    rows=[];seen=set()
    for ordinal in range(h[0]):
        label,p=string(raw,p);f=struct.unpack_from(e+'IHH5B',raw,p);p+=13
        require(f[0]==zlib.crc32(label) and f[3:6]==(ordinal,)*3,'technique identity')
        seen.add(f[0]);rows.append((label,f))
    for i in range(2*h[0]):
        label,p=string(raw,p,256);n,=struct.unpack_from(e+'I',raw,p);p+=4
        require(0<n<=len(raw)-p,'shader extent');p+=n
    require(p<len(raw),'effect descriptor extent')
    return name,h,rows

def build(inputs,out):
    raw={k:Path(v).read_bytes() for k,v in inputs.items()}
    require(all(sha(raw[k])==v for k,v in PINS.items()),'original input pins')
    banks=[]
    for side,e,n in [('pc','<',36),('xb','>',233)]:
        records=archive(raw[side+'_effects'],index_rows(raw[side+'_index'],e),e)
        require(len(records)==n,'effect count')
        banks.append({k:effect(v,k,e) for k,v in records.items()})
    pc,xb=banks
    runs=raw['runs'];n,nr=struct.unpack_from('<II',runs,12)
    require(runs[:12]==b'HSM3MAT1'+struct.pack('<I',1) and (n,nr)==(2597,27132),'source pass bank')
    runkeys={(a,b) for a,b,*_ in struct.iter_unpack('<7I',runs[20:20+n*28])}
    require(runkeys=={(key,i) for key,(_,_,ts) in xb.items() for i in range(len(ts))},'source pass identity')
    # Exact five-plus-two original generic material classes used by the existing owner witness.
    exe=raw['exe'];base=0x400e00;start=0x596d2d
    clsmap={}
    for m in re.finditer(rb'\x68(.{4})\x68(.{4})\x8b[\xc8-\xcf]\xe8(.{4})',exe[start-base:0x59716a-base],re.S):
        if start+m.end()+struct.unpack('<i',m[3])[0]!=0x5c5eae:continue
        a,c=struct.unpack('<II',m[1]+m[2]);require(0x7cc000<=a<0x84be00 and 0x7cc000<=c<0x84be00,'factory string')
        cn,_=string(exe,c-base,128);en,_=string(exe,a-base,128);eid=zlib.crc32(en.upper())
        require(eid in pc and pc[eid][0]==en,'factory effect')
        cid=zlib.crc32(cn);require(cid not in clsmap,'factory duplicate');clsmap[cid]=eid
    classes=[0xbb1a407d,0x80b5ae7b,0x54893704,0x1e91b48a,0x61d217b2,0xa9d2b907,0x9849a260]
    selected={k:clsmap[k] for k in classes}
    # Private owner bank, actual prepared model -> native class and source effect.
    own=raw['owners'];require(own[:8]==b'HSM3AOW1' and struct.unpack_from('<4I',own,8)==(1,697,2806,0),'owner bank')
    stats=Counter();role_counts=Counter()
    for row in struct.iter_unpack('<14I',own[24+697*76:]):
        p=pc[selected[row[7]]][2];x=xb[row[10]][2]
        for i,(label,f) in enumerate(p):
            matches=[j for j,(l,g) in enumerate(x) if l==label and g[0]==f[0]]
            require(len(matches)<=1,'ambiguous role')
            stats['mesh_pass_pairs']+=1
            if matches:
                stats['same_name']+=1;stats['same_ordinal']+=int(matches[0]==i);role_counts[label.decode()]+=1
            else:stats['no_same_name']+=1
    counts=[sum(len(v[2]) for v in b.values()) for b in banks]
    payload=bytearray(struct.pack('<8s6I',b'HSM3TEC1',1,len(pc),len(xb),*counts,len(selected)))
    for b in banks:
        for key,(name,h,rows) in sorted(b.items()):
            payload+=struct.pack('<I64s6B4H',key,name,*h)
            for label,f in rows:payload+=struct.pack('<64sIHH5B',label,*f)
    for cls,eid in sorted(selected.items()):payload+=struct.pack('<II',cls,eid)
    out.mkdir(parents=True,exist_ok=False);(out/'HSM3TEC1.bin').write_bytes(payload)
    report=dict(format='HulkPC-original-technique-identities-v1',pc_effects=len(pc),source_effects=len(xb),pc_passes=counts[0],source_passes=counts[1],native_class_routes=len(selected),owners=2806,stats=dict(sorted(stats.items())),same_roles=dict(sorted(role_counts.items())),bytes=len(payload),sha256=sha(payload),source_pins=PINS,render_equivalence=False,game_verified=False)
    (out/'report.json').write_text(json.dumps(report,indent=2,sort_keys=True)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in PINS:p.add_argument('--'+k.replace('_','-'),required=True,type=Path)
    p.add_argument('--out',required=True,type=Path);a=vars(p.parse_args());o=a.pop('out');build(a,o)
