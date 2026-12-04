#!/usr/bin/env python3
"""Stage the authenticated Category 7 private resource generation.

This does not install a mod or include a Windows ASI. Supply the previously
saved private archives in one input directory. A fresh output directory
is created only after every byte and index/catalog has been verified.
"""
import argparse
import hashlib
import json
import mmap
import os
from pathlib import Path
import shutil
import struct
import tempfile

PINS = {'index.ind': 'fcb9417966204842736271b0672a499bedcd329c6325d5333dd0c8a268f61cb7', 'MODELS.ARC': '64f1115ca06dbd8fea547d677b8184ccf193fc9dfa570306189b43a390f3e5d7', 'TEXTURES.ARC': '74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c', 'PCLEFFEC.ARC': '788f313d516f42b7e33c5ad19032dcb303b5e4e64d6db426f0a6bff07272970e', 'HAVOKS.ARC': 'fdde264f9c2c2e2314733d772deff46d33536f48fca4dcd03f4b22bf480dbbd1', 'HAVOKMOP.ARC': '32350b335f593709143380b75f08e4a9a661f5030248a40e81166a5d74e9a74d', 'SKELETON.ARC': 'c695abff162e68141c9dce95c5a53b18049c953a29f2b6112982572b48b6f7f5', 'QUICKDAT.ARC': 'bd173138aeb4e74dde6154c3a099db6a1a0bf7b62dda0f77804ded007abe9eb9', 'SOUNDS.ARC': '1dac108dc883b13f01a22badec8f9425b1e882925e164180a4dfc2e0c9f9a1ca', 'FMODPROJ.ARC': '6532a8909ec3ca3d6801426548703a6b618c2aa730f143bc86a81d458a7ba2c3', 'WAVEBANK.ARC': 'a3317cabe920749c91881479f90790189f9b145e700eaa5aaf6e5070765b8617', 'DATASETS.ARC': 'ba6517ef946f341f3614d78de2a0c3f589159746f1de54708528cf9ed029b7be', 'ANIMATIO.ARC': '5e2f3b193c1a586dc9134d08096e9f4c7284d50adc9f0a1f233303c40fcce493'}
GROUPS = {'MODELS.ARC': 'Models', 'TEXTURES.ARC': 'Textures', 'PCLEFFEC.ARC': 'PclEffects', 'HAVOKS.ARC': 'Havoks', 'HAVOKMOP.ARC': 'HavokMopps', 'SKELETON.ARC': 'Skeletons', 'QUICKDAT.ARC': 'QuickDatas', 'SOUNDS.ARC': 'Sounds', 'FMODPROJ.ARC': 'FmodProjects', 'WAVEBANK.ARC': 'WaveBanks', 'DATASETS.ARC': 'Datasets', 'ANIMATIO.ARC': 'Animations'}
PROFILE = """; Experimental only: needs a separately built and tested HulkPC.asi.
[Graphics]
ProtectOriginalHUD=1
ForceAnisotropy=16
EnableXboxTextureCache=0
EnableXboxArchiveTextures=0
EnableXboxPersistentTextureCache=0
ExperimentalRepairTimeOfDayBlend=1
ExperimentalDayNightCycleMinutes=60
ExperimentalDayNightCycleAfterAuthoredTime=1
[ResourceBridge]
EnableResourceBridge=1
Category=7
"""
def need(ok, message):
    if not ok:
        raise ValueError(message)

def index(raw):
    need(220<=len(raw)<=8<<20 and struct.unpack_from("<I",raw)[0]==52,"index header")
    o=struct.unpack_from("<53I",raw,4)
    need(o[0]==216 and o[-1]==len(raw)-4 and struct.unpack_from("<I",raw,o[-1])[0]==1000 and all(a<b for a,b in zip(o,o[1:])),"index bounds")
    out={}
    for a,b,c in zip(o[::2],o[1::2],o[2::2]):
        name=raw[a:b].split(b"\0",1)[0].decode("ascii")
        n,=struct.unpack_from("<I",raw,b)
        need(name and name not in out and raw[a:b]==name.encode().ljust(b-a,b"\0") and c-b==4+16*n,"index group")
        keys=struct.unpack_from(f"<{n}I",raw,b+4)
        need(all(x<y for x,y in zip(keys,keys[1:])),"index IDs")
        out[name]={k:struct.unpack_from("<III",raw,b+4+4*n+12*j) for j,k in enumerate(keys)}
    return out

def validate_arc(path,rows):
    with path.open("rb") as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
        end,=struct.unpack_from("<I",m)
        need(4<=end<len(m)-3 and len(m)%32==0,"archive extent "+path.name)
        count,=struct.unpack_from("<I",m,end);at=end+4
        need(count==len(rows),"archive count "+path.name)
        last=4
        for off,n,z in sorted(rows.values()):
            need(not z and n>0 and off>=last and off+n<=end,"archive overlap "+path.name);last=off+n
        need(last==end,"archive data end "+path.name)
        for k,v in sorted(rows.items()):
            need(at+12<=len(m),"archive directory truncated")
            rid,off,n=struct.unpack_from("<III",m,at);at+=12
            need(rid==k and v==(off,n,0),"archive index mismatch "+path.name)
            z=m.find(b"\0",at,min(at+240,len(m)))
            need(z>at and z+9<=len(m),"archive directory name");at=z+9
        need(len(m)-at<32 and not any(m[at:]),"archive padding "+path.name)

def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f,"sha256").hexdigest()

def source_paths(root,name):
    if name=="TEXTURES.ARC":
        whole=root/name
        if whole.is_file():
            return [whole]
        return [root/f"{name}.{part:03}" for part in range(1,5)]
    if name=="FMODPROJ.ARC" and not (root/name).exists():
        return [root/"FMODPROJ(1).ARC"]
    return [root/name]

def stage(source,output):
    source=Path(source).resolve();output=Path(output).resolve()
    need(source.is_dir() and not output.exists() and output!=source and output not in source.parents and source not in output.parents,"choose a fresh independent staging directory")
    need(not (output.parent/"HULK.EXE").exists() and not (output.parent/"Hulk.exe").exists(),"do not stage directly in a game directory")
    # Fail before copying large files if a required component is absent.
    paths={name:source_paths(source,name) for name in PINS}
    need(all(f.is_file() for files in paths.values() for f in files),"missing source component")
    output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".hulk-stage-",dir=output.parent) as temp:
        root=Path(temp)/"candidate";data=root/"HulkBridge"/"Data";data.mkdir(parents=True)
        for name,pin in PINS.items():
            target=data/name
            with target.open("xb") as out:
                for part in paths[name]:
                    with part.open("rb") as src:shutil.copyfileobj(src,out,8<<20)
            need(digest(target)==pin,"SHA256 mismatch "+name)
        g=index((data/"index.ind").read_bytes())
        counts={}
        for name,group in GROUPS.items():
            validate_arc(data/name,g[group]);counts[group]=len(g[group])
        (root/"HulkBridge"/"HulkBridge.map").write_bytes(("HULKBRIDGE-PC-hd-sky-v1\nindex.ind\n"+"\n".join(GROUPS)+"\n").encode("ascii"))
        (root/"HulkPC_HD_Sky_Experimental.ini").write_text(PROFILE,encoding="ascii")
        report={"format":"HulkPC-category7-private-staging-v1","archive_sha256":PINS,"record_counts":counts,
                "archive_bytes":sum((data/n).stat().st_size for n in PINS),"offline_validated":True,
                "asi_included":False,"runtime_verified":False,"installation_approved":False}
        (root/"report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        need(not output.exists(),"output already exists")
        root.rename(output)
    return report

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source",type=Path,required=True);p.add_argument("--out",type=Path,required=True)
    a=p.parse_args();print(json.dumps(stage(a.source,a.out),indent=2))
