"""Index the existing HSM3GEO1 bank; do not reopen any original game archive."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

INDEX_SHA='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
ARC_SHA='dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c'
BANK_SHA='90f843fa070099afe1f6d32b81838fa0d1b096765e910632797695a8076b9889'
DIRECTORY_SHA='ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92'
BANK_BYTES=198593434
COUNT=17143
ROW=struct.Struct('<12IQ32s32s32H')


def need(ok,message):
    if not ok: raise ValueError(message)


def build(report,bank):
    need(report['format']=='HulkPC-native-geometry-candidate-v1' and
         report['source_index_sha256']==INDEX_SHA and report['source_archive_sha256']==ARC_SHA and
         report['bank_sha256']==BANK_SHA,'original geometry report identity')
    rows=report['meshes'];models={v['id']:bytes.fromhex(v['source_sha256']) for v in report['models']}
    need(len(rows)==COUNT and len(models)==len(report['models'])==4174,'geometry report census')
    result=bytearray(struct.pack('<8sIIQ',b'HSM3GIX1',1,COUNT,BANK_BYTES))
    whole=hashlib.sha256();offset=0;previous=None;vertices=indices=skinned=0
    for m in rows:
        model,group,mesh=m['model'],m['source_group_index'],m['source_mesh_index']
        surface,cls,source_offset=m['source_material_index'],m['source_material_class_crc32'],m['source_offset']
        nv,ni,stride,size=m['vertices'],m['indices'],m['stride'],m['bytes']
        decl=bytes.fromhex(m['declaration']);attrs=len(decl)//4;palette=m['source_bone_palette']
        key=(model,group,mesh)
        need((previous is None or key>previous) and model in models and model and cls and source_offset and
             0<=group<10000 and 0<=mesh<10000 and 0<=surface<1024 and
             3<=nv<=65535 and 3<=ni<=65535 and ni%3==0 and nv//2<=ni<=64*nv and
             2<=attrs<=16 and len(decl)==attrs*4 and stride==16*(attrs-1) and
             len(palette)<=31 and len(set(palette))==len(palette) and all(0<=v<=121 for v in palette) and
             offset==m['offset'] and size==64+len(decl)+nv*stride+ni*2 and offset+size<=BANK_BYTES,'geometry row extent/identity')
        payload=bank.read(size);source=models[model];digest=hashlib.sha256(payload).digest()
        need(len(payload)==size and len(source)==32 and payload[:8]==b'HSM3GEO1' and payload[8:40]==source and
             struct.unpack_from('<6I',payload,40)==(model,source_offset,nv,ni,stride,attrs) and
             payload[64:64+len(decl)]==decl and digest.hex()==m['sha256'],'geometry payload identity')
        result.extend(ROW.pack(model,group,mesh,surface,cls,source_offset,nv,ni,stride,attrs,size,len(palette),offset,
                               source,digest,*palette,*([0]*(32-len(palette)))))
        whole.update(payload);offset+=size;previous=key;vertices+=nv;indices+=ni;skinned+=bool(palette)
    need(not bank.read(1) and offset==BANK_BYTES and whole.hexdigest()==BANK_SHA and
         (vertices,indices,skinned)==(2523469,5816121,733),'geometry bank identity')
    need(len(result)==3154336 and hashlib.sha256(result).hexdigest()==DIRECTORY_SHA,'geometry directory identity')
    return bytes(result)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--geometry',type=Path,required=True);p.add_argument('--out',type=Path,required=True)
    a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'fresh private output required')
    with (a.geometry/'geometry.bin').open('rb') as bank: data=build(json.loads((a.geometry/'catalog.json').read_text()),bank)
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('xb') as f:f.write(data)
    print(f'{COUNT} authenticated geometry records, {len(data)} directory bytes')
