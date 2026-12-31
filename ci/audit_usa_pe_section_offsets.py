#!/usr/bin/env python3
"""Verify USA XEX-loaded code bytes against direct VA - ImageBase layout."""
from __future__ import annotations
import argparse, hashlib, json, struct
from pathlib import Path

IMAGE_SHA256="aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
IMAGE_BASE=0x82000000
VFTABLE=0x820498D4
VFTABLE_SHA256="2cb8c5603695e9d2165f72dc829594af35eaf37c0c9dc28803872b15a34d42da"
EXPECTED_VFTABLE=[0x824DA8D0,0x824ED150,0x824CD660,0x824DDEA0,0x824DDF90,0x824D86E8,0x824DA8B8,0x824ED218,0x824ED2A8,0x824ED1B0,0x824ED258,0x824ED208,0x824ED1B8,0x824ED1C8,0x824DDE98,0x824ED1F8]
# name, VA, extent, prior CP digest, correct .text file-offset digest
WINDOWS=[
("cp363_leaf",0x828E4F38,232,"be9fc8288e63100c8a3f6328d271c1087d6499b585f1c011bcda088a8f504c1d","7475f1ea0833ecef6564e141f63c1a2d373de214347420fa1968d06e14d0500d"),
("cp363_parent",0x824F6578,1084,"f811e11f6b8fdb1f7490ce6ba1625127e2d8401c91f1d8766695eca240444a1f","90b18a8ee3818098cc45a5d4662d14ad77202eb396d756c7dc1de3612f218cec"),
("cp366_leaf",0x824CE160,96,"0bf8708fdb6513be72675ea5a4fb55763700163d8c738d49894e738bae48c93b","5122990236323009cd9ba6daa377bcebde9563d36b2cfa6fecf242ca0225aa5b"),
("cp367_parent",0x824CC9B8,128,"abf45a866869a3d6116ffe201588a08abfaf01955c4ab98fc352fc40d12c8d2e","e27ec9c69f4074b08556caa9f3d5f4bfe606d672cb4cfee44775d1a6c93d86f2"),
("cp369_consumer",0x824CCA38,104,"0c466841406533436f775b1d121df682451c8aba16ba02d659be40d171d4ef14","b6ae6ba709b637fbe069f8109c53f98567ad5bfa838f964632a94b04d70e96c3"),
("cp369_wrapper",0x824CCBB0,80,"7fef0714f917261932a83de8f0c9044c9268c471d0ed77db58368a52af4ffa29","00beb53a244f1a649658e0b282610b819814874a7b61b4e75c60498d79e34712"),
("sphere_slot1",0x824ED150,96,"e89a3b266817c8fbee247d5fbe8f33a019ad7d7b64a1519ca96774e7dc5f036e","a03bb1b3de95c16582018bc5306bbae4cce7eb4bd60c06f8b13dee99895c031e"),
("sphere_slot3",0x824DDEA0,108,"d76d566a88a93bc5d0a948d021191d45512b7b805ae0054e1a3131b31f48a986","cc175e26511e7b64ad5e2863d846f6988367dae13cfa2470754b85d85fa90099"),
("sphere_slot4",0x824DDF90,220,"42a3b604c600ceeac60144e238e0e1fe2f93747ef1939a555f5003d393ee2418","4be347dc93f9ea69f3900aae78d8605808107f0d032af37f23705bb7757cd296"),
("sphere_slot8",0x824ED2A8,144,"5dc139d68d5bb312d1e49432f69670de6203b7ec8dd3d249e9a7267f1a4c5f4","34d9884b23fc3be4eeecab85921fef3449b93a7840bdc0a58663c36ee69d14b3"),
("sphere_claimed_helper",0x824ED338,376,"a88aadf4d6b9b122fbb5b14ec3de72ce416a0e8bf70d69a2dccd63e12ee7513a","3ecb840d878b9c35f5c94737f1e7c9dfa8abbbd0a70efca9a0a56051afe4d44a"),
("sphere_slot7",0x824ED218,64,"e1aad2ad7fa6774e6251ba12075e867eabcd015d3b1cf0fe0cf16c3acdbd67c4","58253ca748fceeb1c28132905815fd1370523d93140b3f40e54a0596e180aabb"),
("sphere_slot10",0x824ED258,32,"848dac1d0319c8f3049b3bcff2655096425dadfcf9f8066e49b927eb83559b58","2c6e138107b7b0bcd27f1e382ea002857dac344f9447fdc48d66c568fa0bf70c"),
("sphere_slot11",0x824ED208,16,"6161a6af6d62a82e7af47443f9d3f6d84496b56dc6b9020d258886d9a8dd9f12","d7d27a94aba7d9dc5acca79405b88ce60e63193ee9389cb66523fbdc61b51d50"),
("sphere_slot12",0x824ED1B8,16,"89a169414009f2228661af5fb3c1c9dae319603c6752d96187263f81adbf25c1","16b2be2d27e0908bbb1ac3fa1015c42d67058a378e3301a11ecba2441d894ff0"),
("sphere_slot13",0x824ED1C8,48,"d45f88270f4f2b875b32f627cbc9afbac9723a58a45ba0f5f67f190229e6f62b","1adb1c1adeef4cd0b2bba6f3cbaa44cf20fce207e29d6619a713fbc5dcd17f29"),
("sphere_slot15",0x824ED1F8,16,"6161a6af6d62a82e7af47443f9d3f6d84496b56dc6b9020d258886d9a8dd9f12","9f4bcec412112c947c9c9b55c4b6c3a0818c5dda1b32c1ca29e8399b1a1932bc"),
]
HISTORICAL_EXPECTED_WORDS={0x824ED2F8:0x81230010,0x824F4E34:0x38E100C0}
ZERO_DIRECT_BL_TARGETS=[0x824ED338,0x824ED278,0x828E4F38,0x824F6578,0x824CE160,0x824CC9B8,0x824CCA38,0x824CCBB0]

def digest(data:bytes)->str: return hashlib.sha256(data).hexdigest()

def section_file_offset(sections:dict,image_base:int,va:int)->tuple[int,str]:
    rva=va-image_base
    for name,sec in sections.items():
        extent=sec["virtual_size"] or sec["raw_size"]
        if sec["rva"]<=rva<sec["rva"]+extent:
            inside=rva-sec["rva"]
            if inside>=sec["raw_size"]:
                raise ValueError(f"VA 0x{va:08X} is not file-backed in {name}")
            return sec["raw_ptr"]+inside,name
    raise ValueError(f"VA 0x{va:08X} is outside the PE sections")

def section_loaded_offset(sections:dict,image_base:int,va:int,size:int=1)->tuple[int,str]:
    """Return the RVA in a reconstructed loaded image; do not index a PE file with it."""
    rva=va-image_base
    if size<=0:
        raise ValueError("invalid loaded-image range")
    matches=[]
    for name,sec in sections.items():
        extent=sec["virtual_size"] or sec["raw_size"]
        if sec["rva"]<=rva and rva+size<=sec["rva"]+extent:
            matches.append((rva,name))
    if len(matches)!=1:
        raise ValueError(f"VA 0x{va:08X} is not in one unique loaded section")
    return matches[0]

def section_file_offset(sections:dict,image_base:int,va:int,size:int=1)->tuple[int,str]:
    """Resolve a VA in the decrypted PE file image using section raw coordinates."""
    rva=va-image_base
    if size<=0:
        raise ValueError("invalid PE file range")
    matches=[]
    for name,sec in sections.items():
        extent=sec["virtual_size"] or sec["raw_size"]
        if sec["rva"]<=rva and rva+size<=sec["rva"]+extent:
            within=rva-sec["rva"]
            if within+size>sec["raw_size"]:
                raise ValueError(f"VA 0x{va:08X} is not file-backed in {name}")
            matches.append((sec["raw_ptr"]+within,name))
    if len(matches)!=1:
        raise ValueError(f"VA 0x{va:08X} is not in one unique PE file section")
    return matches[0]

def ppc_bl_target(word:int,pc:int):
    if word>>26!=18 or not(word&1): return None
    disp=word&0x03FFFFFC
    if disp&0x02000000: disp-=0x04000000
    return (disp if word&2 else pc+disp)&0xFFFFFFFF

def observe_guest_instruction(image:bytes,sections:dict,image_base:int,va:int)->dict:
    if va & 3:
        raise ValueError(f"unaligned PPC instruction VA: 0x{va:08X}")
    off,_=section_file_offset(sections,image_base,va,4)
    word=struct.unpack_from(">I",image,off)[0]
    target=ppc_bl_target(word,va)
    return {"va":f"0x{va:08X}","pe_file_offset":f"0x{off:X}",
            "instruction_word":f"0x{word:08X}",
            "decoded_bl_target":None if target is None else f"0x{target:08X}"}

def parse_pe(image:bytes):
    if digest(image)!=IMAGE_SHA256: raise ValueError("USA XEX-loaded basefile SHA-256 mismatch")
    if image[:2]!=b"MZ": raise ValueError("missing MZ header")
    pe=struct.unpack_from("<I",image,0x3C)[0]
    if image[pe:pe+4]!=b"PE\0\0": raise ValueError("invalid PE signature")
    coff=pe+4
    machine,count=struct.unpack_from("<HH",image,coff)
    opt_size=struct.unpack_from("<H",image,coff+16)[0]
    opt=coff+20
    if machine!=0x01F2 or struct.unpack_from("<H",image,opt)[0]!=0x10B:
        raise ValueError("unexpected USA PPC PE format")
    base,size=struct.unpack_from("<II",image,opt+28)
    if base!=IMAGE_BASE: raise ValueError("unexpected PE image base")
    table=opt+opt_size
    sections={}
    for i in range(count):
        at=table+i*40
        name=image[at:at+8].split(b"\0",1)[0].decode("ascii")
        vs,rva,raw_size,raw_ptr=struct.unpack_from("<IIII",image,at+8)
        sections[name]={"rva":rva,"virtual_size":vs,"raw_size":raw_size,"raw_ptr":raw_ptr}
    expected={
        ".text":(0x1B2000,0xBAF523,0x1A6600,0xBAF600),
        ".rdata":(0x400,0xC12DA,0x400,0xC1400),
        ".pdata":(0xC1800,0x42C38,0xC1800,0x42E00),
    }
    for name,want in expected.items():
        sec=sections.get(name)
        if not sec or (sec["rva"],sec["virtual_size"],sec["raw_ptr"],sec["raw_size"])!=want:
            raise ValueError(f"unexpected PE section geometry: {name}")
    return base,size,sections

def audit(image:bytes)->dict:
    base,size,sections=parse_pe(image)
    text=sections[".text"]
    text_va=base+text["rva"]
    text_bytes=image[text["raw_ptr"]:text["raw_ptr"]+text["virtual_size"]]
    rows=[]
    for name,va,n,prior_hash,historical_disk_raw_sha in WINDOWS:
        file_off,section=section_file_offset(sections,base,va,n)
        file_bytes=image[file_off:file_off+n]
        if len(file_bytes)!=n:
            raise ValueError(f"USA PE file-image guest-VA range is truncated: {name}")
        file_sha=digest(file_bytes)
        if file_sha!=historical_disk_raw_sha:
            raise ValueError(f"section-correct USA PE file fingerprint changed: {name}")
        legacy_rva_off,_=section_loaded_offset(sections,base,va,n)
        legacy_rva_bytes=image[legacy_rva_off:legacy_rva_off+n]
        legacy_rva_sha=digest(legacy_rva_bytes) if len(legacy_rva_bytes)==n else ""
        rows.append({
            "name":name,"va":f"0x{va:08X}","bytes":n,"section":section,
            "correct_pe_file_offset":f"0x{file_off:X}",
            "legacy_invalid_rva_direct_offset":f"0x{legacy_rva_off:X}",
            "prior_sha256_retracted":prior_hash,
            "correct_pe_file_sha256":file_sha,
            "legacy_rva_direct_sha256":legacy_rva_sha,
            "prior_matches_correct_pe_file_bytes":prior_hash==file_sha,
        })
    if sum(r["prior_matches_correct_pe_file_bytes"] for r in rows)!=0:
        raise ValueError("retracted RVA-direct fingerprints unexpectedly match corrected PE file bytes")
    vft_off,section=section_file_offset(sections,base,VFTABLE,64)
    vft=image[vft_off:vft_off+64]
    if section!=".rdata" or digest(vft)!=VFTABLE_SHA256:
        raise ValueError("sphere RTTI/vftable fingerprint mismatch")
    targets=list(struct.unpack(">16I",vft))
    if targets!=EXPECTED_VFTABLE: raise ValueError("sphere vftable target table changed")
    historical_address_observations={}
    for va,historical_expected_word in HISTORICAL_EXPECTED_WORDS.items():
        observed=observe_guest_instruction(image,sections,base,va)
        observed["historical_expected_instruction_word"]=f"0x{historical_expected_word:08X}"
        observed["matches_historical_expectation"]=observed["instruction_word"]==f"0x{historical_expected_word:08X}"
        observed["semantic_claim"]="WITHDRAWN_RAW_PE_OFFSET_AUDIT"
        historical_address_observations[f"0x{va:08X}"]=observed
    edges=[]
    for off in range(0,len(text_bytes)-3,4):
        word=struct.unpack_from(">I",text_bytes,off)[0]
        dest=ppc_bl_target(word,text_va+off)
        if dest is not None: edges.append((text_va+off,dest))
    callers={f"0x{target:08X}":sum(1 for _,dest in edges if dest==target) for target in ZERO_DIRECT_BL_TARGETS}
    # Retained as a historical edge census only; prior semantic roles are withdrawn.
    return {
        "schema":"hulk_usa_pe_text_section_offset_audit_v2",
        "status":"PASS_SECTION_CORRECT_PE_FILE_IMAGE",
        "input_sha256":digest(image),"image_base":f"0x{base:08X}",
        "size_of_image":f"0x{size:X}",
        "text_section":{k:f"0x{v:X}" for k,v in text.items()},
        "text_loaded_bytes":len(text_bytes),
        "direct_bl_instruction_count":len(edges),
        "prior_windows":rows,"prior_window_count":len(rows),
        "prior_hashes_matching_correct_pe_file_bytes":sum(r["prior_matches_correct_pe_file_bytes"] for r in rows),
        "historical_disk_raw_hashes_recorded":sum(bool(r["historical_disk_pe_raw_sha256"]) for r in rows),
        "sphere_vftable":{"va":f"0x{VFTABLE:08X}","sha256":digest(vft),"targets":[f"0x{x:08X}" for x in targets]},
        "retracted_address_observations":historical_address_observations,
        "corrected_direct_bl_callers_to_prior_targets":callers,
        "interpretation":"The authenticated input is a decrypted PE file image. Every guest VA read uses PointerToRawData + (VA - ImageBase - SectionRVA); RVA-direct reads are retained only as explicitly invalid historical diagnostics."
    }

def main()->int:
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--mapped-image",type=Path,required=True)
    ap.add_argument("--json-out",type=Path,required=True)
    args=ap.parse_args()
    result=audit(args.mapped_image.read_bytes())
    args.json_out.parent.mkdir(parents=True,exist_ok=True)
    args.json_out.write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
    print(json.dumps({"status":result["status"],"windows":result["prior_window_count"],
      "correct_pe_file_hashes":len([row for row in result["prior_windows"] if row["correct_pe_file_sha256"]]),
      "disk_raw_offsets_diagnostic_only":True,
      "vftable_slots":len(result["sphere_vftable"]["targets"]),
      "direct_bl_count":result["direct_bl_instruction_count"],
      "retracted_address_observations":result["retracted_address_observations"]},indent=2))
    return 0

if __name__=="__main__": raise SystemExit(main())
