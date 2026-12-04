#!/usr/bin/env python3
"""Exact gamma ownership for the original PC/USA Category 7 archive pair.
No shader register is inferred from a material texture ordinal.
"""
import argparse
import hashlib
import json
import mmap
from pathlib import Path
import struct
import tempfile
from contextlib import ExitStack

PINS = {
    "pc_index": "3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a",
    "pc_textures": "a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c",
    "usa_index": "ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d",
    "usa_textures": "fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e",
    "usa_models": "dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c",
    "candidate_index": "fcb9417966204842736271b0672a499bedcd329c6325d5333dd0c8a268f61cb7",
    "candidate_textures": "74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c",
}

def need(ok, why):
    if not ok:
        raise ValueError(why)

def sha(b):
    return hashlib.sha256(b).hexdigest()

def index(b, endian):
    need(len(b) >= 220 and struct.unpack_from(endian+"I", b)[0] == 52, "index header")
    offsets = struct.unpack_from(endian+"53I", b, 4)
    need(offsets[0] == 216 and offsets[-1] == len(b)-4, "index extent")
    result = {}
    for i in range(26):
        a,c,d = offsets[2*i:2*i+3]
        need(a < c < d <= len(b)-4, "index group bounds")
        name = b[a:c].split(bytes(1))[0].decode("ascii")
        n, = struct.unpack_from(endian+"I", b, c)
        need(name not in result and d == c+4+16*n, "index group shape")
        keys = struct.unpack_from(endian+str(n)+"I", b, c+4)
        need(all(x<y for x,y in zip(keys,keys[1:])), "index key order")
        result[name] = dict(zip(keys, struct.iter_unpack(endian+"III", b[c+4+4*n:d])))
    return result

def record(a, rows, k):
    off,n,reserved = rows[k]
    need(not reserved and n>0 and 4<=off<=len(a)-n, "record extent")
    return a[off:off+n]

def signs(raw):
    need(len(raw)>52 and raw[:4]==b"LFXT", "Xbox texture header")
    w=struct.unpack(">13I", raw[-52:])
    return tuple((w[7]>>(2+2*i))&3 for i in range(4))

def materials(raw, textures):
    need(raw[:6]==b"\0\x01\0\0\0\0", "USA model header")
    z=raw.index(0,6)
    count,=struct.unpack_from(">I",raw,z+2)
    need(count<=1024,"material count")
    at=z+6
    for i in range(count):
        z=raw.index(0,at);at=z+1
        w=struct.unpack_from(">11I",raw,at)
        need(w[8]>=12 and at+44+w[8]<=len(raw),"material extent")
        n,=struct.unpack_from(">I",raw,at+52)
        need(n<=7 and 12+4*n<=w[8],"texture ordinal count")
        ids=struct.unpack_from(">"+str(n)+"I",raw,at+56)
        need(all(k in textures for k in ids),"material texture owner")
        yield i,w[10],ids
        at+=44+w[8]

def build(paths,out):
    out=Path(out).resolve()
    paths={k:Path(paths[k]).resolve() for k in PINS}
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,*paths.values())),"private new output")
    with ExitStack() as stack:
        data={}
        for k,p in paths.items():
            f=stack.enter_context(p.open("rb"))
            b=f.read() if k.endswith("index") else stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ))
            need(sha(b)==PINS[k],"input SHA mismatch: "+k)
            data[k]=b
        pc=index(data["pc_index"],"<")
        usa=index(data["usa_index"],">")
        candidate=index(data["candidate_index"],"<")
        p,x,c=(g["Textures"] for g in (pc,usa,candidate))
        need(set(c)==set(p)|set(x),"candidate texture identity")
        sig={k:signs(record(data["usa_textures"],x,k)) for k in x}
        gamma={k for k,v in sig.items() if v==(3,3,3,0)}
        need(all(v in ((0,0,0,0),(3,3,3,0),(1,1,1,1)) for v in sig.values()),"unrecognized source sign")
        rows=[];changed=0;imported=0;gamma_imported=0
        for k in sorted(c):
            raw=record(data["candidate_textures"],c,k)
            original=k in p and raw==record(data["pc_textures"],p,k)
            if not original:
                need(k in x,"unowned imported texture")
                imported+=1;changed+=k in p
                gamma_imported+=k in gamma
            rows.append({"id":f"{k:08x}","source":"pc_original" if original else "xbox_usa",
                         "signs":None if original else list(sig[k]),"gamma_rgb":not original and k in gamma,
                         "native_sha256":sha(raw)})
        surfaces=[];refs=0
        for k in sorted(usa["Models"]):
            for ordinal,cls,ids in materials(record(data["usa_models"],usa["Models"],k),x):
                mask=sum(1<<i for i,t in enumerate(ids) if t in gamma)
                if mask:
                    refs+=mask.bit_count()
                    surfaces.append({"model":f"{k:08x}","material_ordinal":ordinal,"class":f"{cls:08x}",
                                     "texture_ordinal_mask":mask,"texture_ids":[f"{t:08x}" for t in ids]})
        models=len({m["model"] for m in surfaces})
        need((len(x),len(gamma),len(c),imported,changed,gamma_imported,len(surfaces),models,refs)==
             (6669,3897,7305,6038,98,3295,9366,3786,15235),"source inventory drift")
        report={"format":"HulkPC-gamma-owner-catalog-v1","source_pins":PINS,
                "source_textures":len(x),"source_gamma_rgb":len(gamma),"candidate_textures":len(c),
                "imported_xbox":imported,"preserved_pc":len(c)-imported,"imported_gamma_rgb":gamma_imported,
                "gamma_surface_ordinal_occurrences":len(surfaces),"gamma_model_count":models,
                "gamma_material_texture_refs":refs,"material_ordinals_not_gpu_slots":True,
                "runtime_verified":False,"records":rows}
        out.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
            folder=Path(tmp)/"candidate";folder.mkdir()
            (folder/"texture_gamma_owners.json").write_text(json.dumps(report,separators=(",",":"))+"\n",encoding="utf-8")
            (folder/"source_gamma_materials.json").write_text(json.dumps({"format":"HulkPC-gamma-material-ordinals-v1",
                    "records":surfaces,"sampler_mapping_verified":False},separators=(",",":"))+"\n",encoding="utf-8")
            folder.rename(out)
    return {k:v for k,v in report.items() if k!="records"}

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for k in PINS:
        parser.add_argument("--"+k.replace("_","-"),type=Path,required=True)
    parser.add_argument("--out",type=Path,required=True)
    args=parser.parse_args()
    print(json.dumps(build(vars(args),args.out),indent=2))
