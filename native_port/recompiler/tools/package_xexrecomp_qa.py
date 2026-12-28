#!/usr/bin/env python3
"""Package a private USA XEXRecomp + native EoR Vulkan test candidate.

This is intentionally separate from package_runtime.py and cannot pass the
final zero-Xbox NativePC package gate.
"""
from __future__ import annotations
import argparse, hashlib, json, re, struct, zipfile
from pathlib import Path, PurePosixPath

EOR_SOURCE_FILES = {
 "hulk_shader_bank.bin": (32662388, "994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20"),
 "HEORMAT2.bin": (187000, "a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d"),
 "HEORREF1.bin": (353208, "1e41834cbf8047fa69cac92a65db5bc1ba157956905d18041f85a473d0a896a1"),
 "HEORSMP1.bin": (598192, "59e304eb096793fc26c2af77a1e8f59ea78b8217405e6f0fb533491690cb72c1"),
 "HEORVRT1.bin": (373984, "82064e54dd6ca98796b08cc92b1f7063321d8e4ca4386bfe861e4569d54f22cd"),
 "HEORCND1.bin": (501060, "f58d3346f23816d67b40b68e1a770febc96ea85a55be14d35e78e7803bcee123"),
 "HEORPCU1.bin": (143756, "f5a12728f15536fd4c91bf0da8af38ef80c78c2c3fdf583ef2deb9cc71c1703e"),
}
MANIFEST="HULK-XEXRECOMP-QA-MANIFEST.json"
FORBIDDEN_SUFFIXES={".xex",".xbe",".iso",".xiso",".arc",".ind"}
FORBIDDEN_NAMES={"HulkXexNative.exe","HulkXexNative.dll","HulkXexNative_code.dll",
                 "rexruntime.dll","rexgpu-xenos.dll"}
GAME_CODE_LINKAGES={"static_builtin","split_dll"}
REX_MARKERS=(b"rexruntime.dll",b"rexgpu-xenos.dll",b"rexglue",b"rex_define_app",b"make_rex_context")
CRT_NAMES=("msvcp140.dll","msvcp140_atomic_wait.dll","vcruntime140.dll","vcruntime140_1.dll")
FFMPEG_PATTERNS=("avcodec-*.dll","avutil-*.dll","swresample-*.dll")


def valid_sha(value): return isinstance(value,str) and re.fullmatch(r"[0-9a-f]{40}",value) is not None
def sha256_file(path):
    with path.open("rb") as stream: return hashlib.file_digest(stream,"sha256").hexdigest()


def audit_amd64_pe(data):
    image=bytes(data)
    if len(image)<0x100 or image[:2]!=b"MZ": raise ValueError("QA executable is not a PE image")
    offset=struct.unpack_from("<I",image,0x3c)[0]
    if offset<0x40 or offset>len(image)-24 or image[offset:offset+4]!=b"PE\0\0":
        raise ValueError("QA executable PE header is invalid")
    machine=struct.unpack_from("<H",image,offset+4)[0]
    if machine!=0x8664: raise ValueError(f"QA executable is not AMD64 (machine=0x{machine:04X})")
    lowered=image.lower()
    for marker in REX_MARKERS:
        if marker in lowered or marker.decode("ascii").encode("utf-16le") in lowered:
            raise ValueError("QA executable contains forbidden ReXGlue marker: "+marker.decode("ascii"))


def validate_member(name):
    path=PurePosixPath(name)
    if not name or path.is_absolute() or any(p in ("",".","..") for p in path.parts) or ":" in name or "\\" in name:
        raise ValueError("Unsafe QA package path: "+name)
    if path.suffix.casefold() in FORBIDDEN_SUFFIXES:
        raise ValueError("QA package contains a loose Xbox container: "+name)
    if path.parts and path.parts[0].casefold() in {"data","assets","game"}:
        raise ValueError("QA package must not bundle original game-data trees: "+name)


def verify_source_eor(source):
    if source.is_symlink() or not source.is_dir(): raise ValueError("EoR source bank directory is missing")
    children=list(source.iterdir())
    actual={p.name for p in children if p.is_file() and not p.is_symlink()}
    if actual!=set(EOR_SOURCE_FILES) or any(p.is_dir() or p.is_symlink() for p in children):
        raise ValueError("EoR source bank inventory mismatch")
    for name,(size,digest) in EOR_SOURCE_FILES.items():
        path=source/name
        if not path.is_file() or path.is_symlink() or path.stat().st_size!=size:
            raise ValueError("EoR source bank size/type mismatch: "+name)
        if sha256_file(path)!=digest: raise ValueError("EoR source bank SHA-256 mismatch: "+name)


def verify_archive(path,revision,source_tree):
    if not valid_sha(revision) or not valid_sha(source_tree): raise ValueError("Invalid source provenance SHA")
    with zipfile.ZipFile(path) as archive:
        entries=archive.infolist(); names=[e.filename for e in entries]
        folded=[n.casefold() for n in names]
        if len(folded)!=len(set(folded)): raise ValueError("Duplicate QA package member")
        if any(e.is_dir() or e.file_size<=0 for e in entries) or archive.testzip() is not None:
            raise ValueError("QA package contains an empty entry or failed ZIP CRC")
        if MANIFEST not in names: raise ValueError("QA manifest is missing")
        manifest=json.loads(archive.read(MANIFEST))
        expected={
            "schema":1,"source_commit":revision,"source_tree":source_tree,
            "runtime_status":"xexrecomp_usa_qa_candidate","gameplay_certified":False,
            "zero_xbox_compatible":False,"guest_runtime":"Xbox360XEXRecomp",
            "renderer":"NativePort EoR Vulkan host",
        }
        if not isinstance(manifest,dict) or any(manifest.get(k)!=v for k,v in expected.items()):
            raise ValueError("XEXRecomp QA provenance/status mismatch")
        linkage=manifest.get("game_code_linkage")
        if linkage not in GAME_CODE_LINKAGES:
            raise ValueError("QA manifest has an unknown game-code linkage mode")
        hashes=manifest.get("sha256")
        if not isinstance(hashes,dict) or set(hashes)!=set(names)-{MANIFEST}:
            raise ValueError("QA manifest SHA inventory mismatch")
        required={"incredible_hulk.exe","incredible_hulk.toml","dxcompiler.dll","dxil.dll",
                  "FFmpeg-LICENSE.txt","LICENSE.upstream.txt","XEXRECOMP-QA-README.txt",*CRT_NAMES}
        if not required.issubset(names): raise ValueError("QA package lacks required runtime members")
        expected_names=set(required)
        if linkage=="split_dll":
            expected_names.add("incredible_hulk.dll")
        elif "incredible_hulk.dll" in names:
            raise ValueError("Static built-in package unexpectedly contains a separate game-code DLL")
        expected_names.update("eor_offline/"+name for name in EOR_SOURCE_FILES)
        for pattern in FFMPEG_PATTERNS:
            matches=[name for name in names if PurePosixPath(name).match(pattern)]
            if len(matches)!=1: raise ValueError("QA package must contain exactly one "+pattern)
            expected_names.add(matches[0])
        if set(names)!=(expected_names|{MANIFEST}):
            raise ValueError("QA package contains unallowlisted or missing runtime members")
        audit_amd64_pe(archive.read("incredible_hulk.exe"))
        if linkage=="split_dll":
            audit_amd64_pe(archive.read("incredible_hulk.dll"))
        if FORBIDDEN_NAMES.intersection(names): raise ValueError("QA package contains a ReX/duplicate runtime sidecar")
        eor={n.removeprefix("eor_offline/") for n in names if n.startswith("eor_offline/")}
        if eor!=set(EOR_SOURCE_FILES): raise ValueError("QA EoR bank inventory mismatch")
        for name in names:
            validate_member(name)
            if name==MANIFEST: continue
            payload=archive.read(name)
            if hashlib.sha256(payload).hexdigest()!=hashes[name]:
                raise ValueError("QA package SHA-256 mismatch: "+name)
            if name.startswith("eor_offline/"):
                bank=PurePosixPath(name).name; size,digest=EOR_SOURCE_FILES[bank]
                if len(payload)!=size or hashes[name]!=digest:
                    raise ValueError("QA EoR bank fingerprint mismatch: "+bank)
    return sorted(names)


def package(build,crt,project,output,revision,source_tree,eor_source,game_code_linkage="static_builtin"):
    if not valid_sha(revision) or not valid_sha(source_tree): raise ValueError("Invalid source provenance SHA")
    if game_code_linkage not in GAME_CODE_LINKAGES:
        raise ValueError("Unsupported game-code linkage mode: "+str(game_code_linkage))
    exe=build/"incredible_hulk.exe"
    code_dll=build/"incredible_hulk.dll"
    if not exe.is_file() or exe.is_symlink(): raise ValueError("incredible_hulk.exe was not built")
    audit_amd64_pe(exe.read_bytes())
    if game_code_linkage=="split_dll":
        if not code_dll.is_file() or code_dll.is_symlink():
            raise ValueError("Split-DLL linkage requires the built incredible_hulk.dll")
        audit_amd64_pe(code_dll.read_bytes())
    elif code_dll.exists():
        raise ValueError("Static built-in linkage cannot ship an unrelated incredible_hulk.dll")
    forbidden=sorted(n for n in FORBIDDEN_NAMES if (build/n).exists())
    if forbidden: raise ValueError("Forbidden ReX/duplicate runtime sidecars: "+", ".join(forbidden))
    for path in build.rglob("*"):
        if path.is_file() and path.suffix.casefold() in FORBIDDEN_SUFFIXES:
            raise ValueError("Build output contains a loose Xbox container: "+path.relative_to(build).as_posix())
    files={}
    def add(name,path):
        if name in files or not path.is_file() or path.is_symlink() or path.stat().st_size==0:
            raise ValueError("Missing, duplicate or invalid QA package member: "+name)
        files[name]=path
    add("incredible_hulk.exe",exe)
    if game_code_linkage=="split_dll":
        add("incredible_hulk.dll",code_dll)
    for name in ("dxcompiler.dll","dxil.dll","FFmpeg-LICENSE.txt"): add(name,build/name)
    for pattern in FFMPEG_PATTERNS:
        matches=sorted(build.glob(pattern))
        if len(matches)!=1: raise ValueError(f"Expected exactly one {pattern}; found {len(matches)}")
        add(matches[0].name,matches[0])
    for name in CRT_NAMES: add(name,crt/name)
    add("LICENSE.upstream.txt",project/"LICENSE.upstream.txt")
    add("XEXRECOMP-QA-README.txt",project/"XEXRECOMP-QA-README.txt")
    add("incredible_hulk.toml",project.parent/"incredible_hulk.toml")
    source=Path(eor_source); verify_source_eor(source)
    for name in EOR_SOURCE_FILES: add("eor_offline/"+name,source/name)
    for name in files: validate_member(name)
    hashes={name:sha256_file(file) for name,file in files.items()}
    manifest={"schema":1,"source_commit":revision,"source_tree":source_tree,
              "runtime_status":"xexrecomp_usa_qa_candidate","gameplay_certified":False,
              "zero_xbox_compatible":False,"guest_runtime":"Xbox360XEXRecomp",
              "game_code_linkage":game_code_linkage,
              "renderer":"NativePort EoR Vulkan host","sha256":hashes}
    output.parent.mkdir(parents=True,exist_ok=True); temporary=output.with_suffix(output.suffix+".tmp")
    try:
        with zipfile.ZipFile(temporary,"w",compression=zipfile.ZIP_DEFLATED,compresslevel=4) as archive:
            for name,file in sorted(files.items()): archive.write(file,name)
            archive.writestr(MANIFEST,json.dumps(manifest,indent=2,sort_keys=True)+"\n")
        verify_archive(temporary,revision,source_tree); temporary.replace(output)
    finally: temporary.unlink(missing_ok=True)
    print(f"[HULK/XEXRECOMP-QA] {len(files)} allowlisted files; {output.stat().st_size} bytes; NOT zero-Xbox")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify-archive",type=Path)
    parser.add_argument("--revision"); parser.add_argument("--source-tree")
    parser.add_argument("--build",type=Path); parser.add_argument("--crt",type=Path)
    parser.add_argument("--project",type=Path); parser.add_argument("--output",type=Path)
    parser.add_argument("--eor-source",type=Path)
    parser.add_argument("--game-code-linkage",choices=sorted(GAME_CODE_LINKAGES),default="static_builtin",
                        help="static_builtin embeds PPC translations in the EXE; split_dll ships incredible_hulk.dll")
    args=parser.parse_args()
    if args.verify_archive:
        if not args.revision or not args.source_tree: parser.error("--verify-archive requires --revision and --source-tree")
        verify_archive(args.verify_archive,args.revision,args.source_tree)
        print("[HULK/XEXRECOMP-QA] Provenance, PE architecture, EoR bank hashes and ZIP inventory verified"); return
    required={"--revision":args.revision,"--source-tree":args.source_tree,"--build":args.build,
              "--crt":args.crt,"--project":args.project,"--output":args.output,"--eor-source":args.eor_source}
    missing=[k for k,v in required.items() if v is None]
    if missing: parser.error("build mode requires "+", ".join(missing))
    package(args.build,args.crt,args.project,args.output,args.revision,args.source_tree,args.eor_source,
            args.game_code_linkage)


if __name__=="__main__": main()
