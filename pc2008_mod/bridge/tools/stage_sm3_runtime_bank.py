#!/usr/bin/env python3
"""Retrieve and authenticate existing private FXC/ABI banks without recompiling.
No publication, no extraction into the game, no shader runtime acceptance.
"""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import subprocess
import tempfile
import zipfile

REPO="AD010/hulk-cloud"
TAG="hulk-ci-input-on-publish"
ASSETS={
    "Hulk-PC-SM3-CONSOLIDATED-PRIVATE-47139505376.zip":(8036212,"f8a10f718f899fc730a0f8f2b524f6d6089b21a80fb3ab1eca0713996f2887ce"),
    "Hulk-PC-SM3-ABI-PRIVATE-47142664403.zip":(360162,"2a18e72714da40a5b123e771b10ab7fa42df956d633de846f47ecf863f7cbb62"),
}
GAMMA_ASSET="HSM3GNV1-private-47409690095-1.bin"
GAMMA_SHA="1dedb4cd007b748297c095d9eb9b79492e4ac4cbf0d2f5f9d79ba523bf35bd1f"
GAMMA_BYTES=400380
ABI_SHA="dcd5d974624752545b3bde7f2f77cc86e45470bb8ecb2c27365ac63d1bccb540"
MAT_SHA="d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92"
PROGRAM=re.compile(r"[0-9a-f]{64}(?:\.vs_3_0|\.alpha[01]\.ps_3_0)\.bin\Z")

def need(ok,why):
    if not ok:
        raise ValueError(why)

def sha(raw):
    return hashlib.sha256(raw).hexdigest()

def verify_asset(path,name):
    size,digest=ASSETS[name]
    need(path.is_file() and path.stat().st_size==size,"private archive size mismatch: "+name)
    with path.open("rb") as stream:
        need(hashlib.file_digest(stream,"sha256").hexdigest()==digest,"private archive SHA mismatch: "+name)

def members(z):
    infos=z.infolist()
    need(len(infos)<=30000,"ZIP member count")
    result={}
    seen=set()
    for i in infos:
        name=i.filename
        # Compress-Archive may use Windows separators. Normalize only paths
        # used for lookups; no ZIP-supplied path is passed to the filesystem.
        normalized=name.replace("\\","/").rstrip("/")
        parts=normalized.split("/")
        need(normalized and not normalized.startswith("/") and
             all(p not in ("",".","..") and ":" not in p for p in parts) and
             normalized.casefold() not in seen and
             not stat.S_ISLNK(i.external_attr>>16),"unsafe or duplicate ZIP member")
        seen.add(normalized.casefold())
        if not i.is_dir() and not name.endswith("\\"):
            result[normalized]=i
    return result

def parse_abi(data):
    need(len(data)>=24 and data[:8]==b"HSM3ABI1","ABI header")
    version,np,nr,no=struct.unpack_from("<4I",data,8)
    need(version==1 and np==7791 and nr==2597 and no<=np*256 and
         len(data)==24+80*np+20*nr+20*no,"ABI extent")
    programs=[];names=set();at=24;next_op=0
    for _ in range(np):
        source=data[at:at+32].hex();digest=data[at+32:at+64].hex()
        stage,variant,first,count=struct.unpack_from("<4I",data,at+64);at+=80
        need((stage,variant) in ((1,0),(2,1),(2,2)) and
             first==next_op and count<=256 and first+count<=no,"ABI program row")
        name=source+(".vs_3_0.bin" if stage==1 else f".alpha{variant-1}.ps_3_0.bin")
        need(name not in names,"duplicate native program")
        names.add(name);programs.append((source,digest,stage,variant,name));next_op+=count
    need(next_op==no,"ABI operation coverage")
    passes=set();used=set()
    for _ in range(nr):
        effect,ordinal,v,a,b=struct.unpack_from("<5I",data,at);at+=20
        need(max(v,a,b)<np and len({v,a,b})==3 and not used.intersection((v,a,b)) and
             (effect,ordinal) not in passes,"ABI pair ownership")
        need(programs[v][2:4]==(1,0) and programs[a][2:4]==(2,1) and
             programs[b][2:4]==(2,2) and programs[a][0]==programs[b][0],"ABI stage/variant")
        used.update((v,a,b));passes.add((effect,ordinal))
    need(len(used)==np,"ABI program coverage")
    return programs,passes

def verify_material(data,passes):
    need(len(data)==832432 and sha(data)==MAT_SHA and data[:8]==b"HSM3MAT1" and
         struct.unpack_from("<3I",data,8)==(1,2597,27132),"material table identity")
    keys=set();next_run=0
    for i in range(2597):
        e,o,g0,g1,g2,first,count=struct.unpack_from("<7I",data,20+28*i)
        need((e,o) not in keys and g0==83 and g1<=4095 and g2==34 and
             first==next_run and first+count<=27132,"material pass row")
        keys.add((e,o));next_run+=count
    need(keys==passes and next_run==27132,"material/ABI pass mismatch")

def check_native(code,stage):
    need(12<=len(code)<=524288 and len(code)%4==0,"native program size")
    words=struct.unpack("<%dI"%(len(code)//4),code)
    need(words[0]==(0xfffe0300 if stage==1 else 0xffff0300),"native stage")
    at=1
    while at<len(words):
        token=words[at];op=token&65535
        if op==65535:
            need(token==65535 and at==len(words)-1,"native END")
            return
        n=(token>>16)&32767 if op==65534 else (token>>24)&15
        need(not token&0x80000000 and (op!=65534 or n) and at+1+n<=len(words),"native token extent")
        at+=1+n
    raise ValueError("missing native END")

def validate_programs(z,programs,destination=None):
    index={}
    for name,info in members(z).items():
        leaf=PurePosixPath(name).name
        if not PROGRAM.fullmatch(leaf):
            continue
        need(leaf not in index,"duplicate program basename")
        index[leaf]=info
    expected={p[4] for p in programs}
    need(set(index)==expected,"incomplete or extra native program set")
    for _,digest,stage,_,name in programs:
        info=index[name]
        need(12<=info.file_size<=524288,"native ZIP member extent")
        code=z.read(info)
        need(sha(code)==digest,"native program SHA mismatch: "+name)
        check_native(code,stage)
        if destination is not None:
            with (destination/name).open("xb") as f:
                f.write(code)

def stage(consolidated,abi_archive,materials=None,out=None,gamma=None):
    names=list(ASSETS)
    verify_asset(consolidated,names[0]);verify_asset(abi_archive,names[1])
    with zipfile.ZipFile(abi_archive) as z:
        matches=[v for k,v in members(z).items() if PurePosixPath(k).name=="HSM3ABI1.bin"]
        need(len(matches)==1 and matches[0].file_size==1162204,"ABI member identity")
        abi=z.read(matches[0])
    need(sha(abi)==ABI_SHA,"ABI table SHA mismatch")
    programs,passes=parse_abi(abi)
    mat=None
    if materials is not None:
        need(materials.is_file() and materials.stat().st_size==832432,"material file size")
        mat=materials.read_bytes();verify_material(mat,passes)
    gamma_data=None
    if gamma is not None:
        need(gamma.is_file() and gamma.stat().st_size==GAMMA_BYTES,'gamma bank size')
        gamma_data=gamma.read_bytes()
        need(sha(gamma_data)==GAMMA_SHA and gamma_data[:8]==b'HSM3GNV1' and
             struct.unpack_from('<2I',gamma_data,8)==(1,98) and gamma_data[24:56]==bytes.fromhex(ABI_SHA),
             'verified native gamma identity')
    report={"native_programs":len(programs),"passes":len(passes),"abi_sha256":ABI_SHA,
            "material_table_verified":mat is not None,"gamma_programs":98 if gamma_data is not None else 0,"runtime_verified":False,"installation_approved":False}
    if out is None:
        with zipfile.ZipFile(consolidated) as z:
            validate_programs(z,programs)
        return report
    need(mat is not None,"staging requires authenticated HSM3MAT1.bin")
    out=out.resolve()
    location=Path(__file__).resolve()
    repo=location.parents[3] if location.parent.name=="tools" and location.parent.parent.name=="bridge" and location.parent.parent.parent.name=="pc2008_mod" else None
    need(not out.exists() and (repo is None or (out!=repo and repo not in out.parents)),"new private output required")
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        candidate=Path(tmp)/"SM3";candidate.mkdir()
        dest=candidate/"programs";dest.mkdir()
        with zipfile.ZipFile(consolidated) as z:
            validate_programs(z,programs,dest)
        (candidate/"HSM3ABI1.bin").write_bytes(abi)
        (candidate/"HSM3MAT1.bin").write_bytes(mat)
        if gamma_data is not None:(candidate/"HSM3GNV1.bin").write_bytes(gamma_data)
        (candidate/"report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        candidate.rename(out)
    return report

def download(directory):
    # Use the current authenticated gh session (or existing CI GH_TOKEN).
    # Never print or retrieve token contents.
    result=subprocess.run(["gh","api","repos/"+REPO,"--jq",".private"],
                          check=True,capture_output=True,text=True,timeout=60)
    need(result.stdout.strip()=="true","private repository not confirmed")
    for name in ASSETS:
        path=directory/name
        if not path.exists():
            subprocess.run(["gh","release","download",TAG,"--repo",REPO,
                            "--pattern",name,"--dir",str(directory)],check=True,timeout=180)
        verify_asset(path,name)
    return tuple(directory/n for n in ASSETS)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--download",type=Path)
    p.add_argument("--consolidated",type=Path);p.add_argument("--abi",type=Path)
    p.add_argument("--materials",type=Path);p.add_argument("--out",type=Path)
    p.add_argument("--gamma",type=Path,help="optional independently pinned run 331 bank")
    a=p.parse_args()
    if a.download:
        need(not a.consolidated and not a.abi,"choose download or existing archives")
        a.download.mkdir(parents=True,exist_ok=True)
        consolidated,abi=download(a.download)
    else:
        need(a.consolidated is not None and a.abi is not None,"both private archives required")
        consolidated,abi=a.consolidated,a.abi
    print(json.dumps(stage(consolidated,abi,a.materials,a.out,a.gamma),sort_keys=True))

if __name__=="__main__":
    main()
