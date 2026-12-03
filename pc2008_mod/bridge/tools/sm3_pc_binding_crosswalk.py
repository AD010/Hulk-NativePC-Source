#!/usr/bin/env python3
"""Private original PC/Xenos named-constant crosswalk, not a runtime binding approval.
Preserves source register ranges, including arrays, matrices and samplers.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile

from sm3_effect_pass_catalog import catalog
from sm3_source_contract import audit
from build_hulk_pc_bridge import parse_index
from d3d9_programs import program_end


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def pc_bindings(code, stage):
    require(stage in ('VS','PS') and 12<=len(code)<=524288, 'PC shader extent')
    version, comment = struct.unpack_from('<II',code)
    require(version==(0xfffe0200 if stage=='VS' else 0xffff0200) and
            program_end(code,0)==len(code) and comment&65535==65534 and
            code[8:12]==b'CTAB', 'PC shader profile/CTAB')
    size=(comment>>16)&32767
    require(size>=8 and 8+4*size<=len(code), 'PC CTAB extent')
    table=code[12:8+4*size]
    h,_,v,count,at,_,_=struct.unpack_from('<7I',table)
    require(h==28 and v==version and count<=256 and
            (not count or 28<=at and at+20*count<=len(table)), 'PC CTAB header')
    rows=[];names=set();occupied=set()
    limits=(16,16,256,0) if stage=='VS' else (16,16,32,16)
    for i in range(count):
        name_at,rs,reg,slots,reserved,ty,default=struct.unpack_from('<I4H2I',table,at+20*i)
        require(28<=name_at<len(table) and 28<=ty<=len(table)-16 and rs<4 and
                slots>0 and reg+slots<=limits[rs] and
                (not default or 28<=default<=len(table)-4), 'PC binding extent')
        end=table.find(b'\0',name_at,min(len(table),name_at+129))
        require(end>name_at and re.fullmatch(rb'[A-Za-z_]\w*',table[name_at:end]), 'PC binding name')
        name=table[name_at:end].decode('ascii')
        cls,typ,r,c,e,m,mo=struct.unpack_from('<6HI',table,ty)
        require(0<=cls<=4 and 1<=r<=4 and 1<=c<=4 and e>0 and not m and not mo, 'PC binding shape')
        span={(rs,k) for k in range(reg,reg+slots)}
        require(name not in names and not occupied.intersection(span),'PC duplicate or overlapping binding')
        names.add(name);occupied.update(span)
        rows.append(dict(name=name,register_set=rs,register=reg,registers=slots,
                         parameter_class=cls,parameter_type=typ,rows=r,columns=c,elements=e,
                         reserved=reserved,default_offset=default))
    return rows


SHAPE=('register_set','registers','parameter_class','parameter_type','rows','columns','elements')


def compare(pc,xbox):
    p={r['name']:r for r in pc};x={r['name']:r for r in xbox}
    require(len(p)==len(pc) and len(x)==len(xbox),'duplicate source names')
    matched=[];conflicts=[]
    for name in sorted(p.keys()&x.keys()):
        a,b=p[name],x[name]
        if any(a[k]!=b[k] for k in SHAPE):
            conflicts.append({'name':name,'pc':a,'xbox':b})
        else:
            matched.append({'name':name,'register_set':a['register_set'],
                            'pc_register':a['register'],'xbox_register':b['register'],
                            'registers':a['registers']})
    return {'matched':matched,'conflicts':conflicts,
            'pc_only':[p[n] for n in sorted(p.keys()-x.keys())],
            'xbox_only':[x[n] for n in sorted(x.keys()-p.keys())]}


def build(bank,index,arc):
    passes=catalog(bank,index,arc)
    source=audit(bank)
    pc={};occurrences=[]
    rows=dict(parse_index(index))['ShaderEffects']
    for key,effect in passes['pc'].items():
        off,size,_=rows[key];payload=arc[off:off+size]
        for t in effect['techniques']:
            for stage in ('vs','ps'):
                p=t[stage];code=payload[p['offset']:p['offset']+p['size']]
                require(hashlib.sha256(code).hexdigest()==p['sha256'],'PC program identity')
                b=pc_bindings(code,stage.upper())
                if p['sha256'] in pc:
                    require(pc[p['sha256']]==b,'PC same-digest binding change')
                else:pc[p['sha256']]=b
                occurrences.append({'effect':key,'ordinal':t['ordinal'],'stage':stage,'sha256':p['sha256']})
    mapped=[]
    for m in passes['same_name_techniques']:
        key=m['effect'];p=passes['pc'][key]['techniques'][m['pc_ordinal']]
        x=passes['xbox'][key]['techniques'][m['xbox_ordinal']]
        for stage in ('vs','ps'):
            ph,xh=p[stage]['sha256'],x[stage]['sha256']
            result=compare(pc[ph],source['shaders'][xh]['bindings'])
            mapped.append(dict(effect=key,technique=m['technique'],stage=stage,pc_sha256=ph,
                               xbox_sha256=xh,**result))
    totals={k:sum(len(r[k]) for r in mapped) for k in ('matched','conflicts','pc_only','xbox_only')}
    require(len(pc)==46 and len(occurrences)==196 and len(mapped)==16 and
            totals=={'matched':24,'conflicts':0,'pc_only':9,'xbox_only':4}, 'original corpus crosswalk drift')
    return {'format':'HulkPC-source-binding-crosswalk-v1','pc_programs':pc,'pc_occurrences':occurrences,
            'source_stage_maps':mapped,'totals':totals,'compiled_register_mapping_verified':False,
            'material_state_verified':False,'runtime_verified':False}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('bank','pc-index','pc-archive','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[3]
    require(not out.exists() and out!=root and root not in out.parents,'private new output required')
    with zipfile.ZipFile(a.bank) as bank:
        report=build(bank,a.pc_index.read_bytes(),a.pc_archive.read_bytes())
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2)
    print(json.dumps(report['totals']))


if __name__=='__main__':main()
