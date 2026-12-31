#!/usr/bin/env python3
"""Read-only USA PE-file PData/function-boundary and candidate direct-BL audit.

The restored XEX basefile is a decrypted PE file image, not a loaded image.
Every section read uses PointerToRawData + (RVA - section RVA). An external
SHA-pinned PData CSV is optional and must exactly match embedded .pdata.
Legacy PPC instruction expectations from RVA-direct reads are quarantined.
"""
from __future__ import annotations
import argparse, csv, hashlib, json, struct
from pathlib import Path

USA_PE_FILE_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
USA_MAPPED_SHA256 = USA_PE_FILE_SHA256  # legacy constant name; bytes are a PE file image
USA_MAPPED_SIZE = 21_594_112
USA_CYLINDER_FINISH_GLOBAL_VA = 0x82E28F90
# Former RVA-direct value, retained only as a historical observation (not an acceptance gate).\nUSA_CYLINDER_FINISH_GLOBAL_INITIAL_BITS = 0xBF800000
USA_PDATA_SHA256 = "155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a"
IMAGE_BASE = 0x82000000
MACHINE = 0x01F2
REPORTED_LABELS = (
    0x824D2EC8,0x824D30B0,0x824D31D0,0x824D34B8,0x824D38C0,
    0x824D41F0,0x824D4358,0x824D4598,0x824D4900,
    0x824D5790,0x824D5798,0x824D57A0,0x824D6160,0x824D6168,
    0x824D76C8,0x82891C38,0x82891E28,
)
WATCHED_STARTS = (
    0x824D2EA8,0x824D3088,0x824D3120,0x824D3490,0x824D3848,
    0x824D41E8,0x824D42B8,0x824D4380,0x824D43E8,0x824D4510,
    0x824D45B0,0x824D48D0,0x824D4938,0x824D5B28,0x824D6140,
    0x824D61B8,0x824D6220,0x824D6548,0x824D65E0,0x824D76C8,
)
# Legacy RVA-direct UP/command-buffer candidates from the pre-CP377 audit.
# Their instruction expectations are withdrawn; corrected PE-file reads below
# are observations only and do not assert public XDK API names.
UP_WATCHED_STARTS = (
    0x826763C8,0x8288D458,0x8288D908,0x8288D950,
    0x8288DE90,0x8288DF30,0x8288E318,0x82891C38,0x82891E28,
)
# Historical RVA-direct observations claimed one BL in the DE90 interval and
# three non-BL sites. CP377 withdrew those bytes; these constants are retained
# only as legacy comparison candidates against corrected PE-file observations.
UP_EXPECTED_BL_EDGES = (
    (0x8288DE90,0x8288DE90,0x82891E28,0x82891C38),
)
UP_EXPECTED_NON_BL_INSTRUCTIONS = (
    (0x8288DE90,0x8288DED4,0x38FE0014,"addi r7,r30,0x14"),
    (0x8288DE90,0x8288DEF0,0x390B0200,"addi r8,r11,0x200"),
    (0x8288DE90,0x8288DF1C,0x3B000013,"li r24,0x13"),
)
# The addresses below were used in an earlier CP283/CP284 owner map.
# Their old expected words came from RVA-direct reads and are quarantined.
# The current report records corrected PE-file bytes and PData extents only.
EOR_DISPUTED_ADDRESS_SPECS = (
    (0x824D2EC8,0x2B0B0000,0x824D2EA8,0x824D2F78),
    (0x824D30B0,0x4E800421,0x824D3088,0x824D30C4),
    (0x824D31D0,0x419A0070,0x824D3120,0x824D32E8),
    (0x824D34B8,0x7CBD2B78,0x824D3490,0x824D3510),
    (0x824D38C0,0x807C0008,0x824D3848,0x824D38F4),
    (0x824D41F0,0x9421FF50,0x824D41E8,0x824D429C),
    (0x824D4358,0x3B7BFFF8,0x824D42B8,0x824D437C),
    (0x824D4598,0x91230008,None,None),
    (0x824D4900,0x83DF0008,0x824D48D0,0x824D4934),
    (0x824D5790,0x91430004,None,None),
    (0x824D5798,0x4E800020,None,None),
    (0x824D57A0,0x48001F28,None,None),
    (0x824D6160,0x7CA32B78,0x824D6140,0x824D61A0),
    (0x824D6168,0x917F0000,0x824D6140,0x824D61A0),
    (0x824D76C8,0x7D8802A6,0x824D76C8,0x824D779C),
)

# Historical XDK capture-kind candidate mapping from the repository enum.
# The old caller pairs were derived from RVA-direct bytes and are withdrawn;
# section-correct byte matches do not independently prove API identity or ABI.
XDK_ENTRY_SPECS = (
    {"address":0x8288D8F8,"kind":3,"kind_name":"EndVertices",
     "direct_callers":((0x82676344,0x82676328),)},
    {"address":0x8288DF30,"kind":0,"kind_name":"DrawVertices",
     "direct_callers":((0x82676430,0x82676400),)},
    {"address":0x8288E318,"kind":1,"kind_name":"DrawIndexedVertices",
     "direct_callers":((0x82640614,0x82640578),(0x8264164C,0x82641618),
                       (0x8265B53C,0x8265B420),(0x82668184,0x826680B8),
                       (0x8266899C,0x826688D0))},
)
XDK_KIND_ENUM = {
    0:"DrawVertices",
    1:"DrawIndexedVertices",
    2:"DrawVerticesUP",
    3:"EndVertices",
    4:"DrawIndexedVerticesUP",
}

def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()

def u16(data: bytes, off: int) -> int:
    if off < 0 or off+2 > len(data): raise ValueError("truncated PE16 field")
    return struct.unpack_from("<H",data,off)[0]

def u32(data: bytes, off: int) -> int:
    if off < 0 or off+4 > len(data): raise ValueError("truncated PE32 field")
    return struct.unpack_from("<I",data,off)[0]

def read_pe_u32be(image: bytes, image_base: int, sections: dict, address: int) -> int:
    """Read one big-endian PPC word through the owning PE section's raw offset."""
    rva=address-image_base
    for name,(_,_,record) in sections.items():
        if record["rva"]<=rva and rva+4<=record["rva"]+record["size"]:
            within=rva-record["rva"]
            if within+4>record["raw_size"]:
                raise ValueError(f"PE VA is not file-backed in {name}: 0x{address:08X}")
            offset=record["raw_ptr"]+within
            if offset<0 or offset>len(image)-4:
                raise ValueError(f"PE file offset outside USA image: 0x{address:08X}")
            return struct.unpack_from(">I",image,offset)[0]
    raise ValueError(f"PE VA outside file-backed sections: 0x{address:08X}")


def mapped_sections(image: bytes):
    """Read section metadata and file-backed bytes from the decrypted PE image.

    The XEX basic-block restore yields a PE file image. Section content is at
    PointerToRawData; VA-to-file translation is section-specific. The legacy
    function name is retained for callers, but returned section bytes are raw
    file-backed data, never RVA-indexed slices of this file.
    """
    if len(image)<0x40 or image[:2]!=b"MZ": raise ValueError("missing MZ header")
    pe=u32(image,0x3c)
    if pe>len(image) or len(image)-pe<24 or image[pe:pe+4]!=b"PE\0\0":
        raise ValueError("invalid PE signature/offset")
    coff=pe+4
    machine,count=u16(image,coff),u16(image,coff+2)
    optional=u16(image,coff+16)
    if machine!=MACHINE: raise ValueError(f"unexpected PE machine 0x{machine:04X}")
    if not 1<=count<=96: raise ValueError("invalid PE section count")
    opt=coff+20
    if optional<96 or opt+optional>len(image) or u16(image,opt)!=0x10b:
        raise ValueError("invalid PE32 optional header")
    base,size=u32(image,opt+28),u32(image,opt+56)
    if base!=IMAGE_BASE or not 0<size<=0xFFFFFFFF or size>len(image):
        raise ValueError("unexpected image base/size or truncated PE file image")
    table=opt+optional
    sections={}
    for i in range(count):
        at=table+40*i
        if at+40>len(image): raise ValueError("truncated PE section table")
        name=image[at:at+8].split(b"\0",1)[0].decode("ascii","strict")
        virtual_size,rva,raw_size,raw_ptr=struct.unpack_from("<IIII",image,at+8)
        extent=virtual_size or raw_size
        if (not rva or not extent or rva+extent>size or raw_size<=0 or
                raw_ptr+raw_size>len(image)):
            raise ValueError(f"invalid PE file/virtual section extent: {name}")
        if name in sections: raise ValueError(f"duplicate section: {name}")
        sections[name]={"rva":rva,"size":extent,"raw_size":raw_size,
                        "raw_ptr":raw_ptr,"mapped_size":extent}
    for required in (".text",".pdata"):
        if required not in sections: raise ValueError(f"missing PE {required} section")
    spans=sorted((record["rva"],record["rva"]+record["size"],name)
                 for name,record in sections.items())
    for previous,current in zip(spans,spans[1:]):
        if current[0]<previous[1]:
            raise ValueError(f"overlapping PE virtual sections: {previous[2]} / {current[2]}")
    result={}
    raw_spans=[]
    for name,record in sections.items():
        section_start=record["raw_ptr"]
        data=image[section_start:section_start+record["raw_size"]]
        if len(data)!=record["raw_size"]:
            raise ValueError(f"truncated PE raw section: {name}")
        raw_spans.append((section_start,section_start+record["raw_size"],name))
        result[name]=(base+record["rva"],data,record)
    raw_spans.sort()
    for previous,current in zip(raw_spans,raw_spans[1:]):
        if current[0]<previous[1]:
            raise ValueError(f"overlapping PE raw sections: {previous[2]} / {current[2]}")
    return base,size,result


def reconstruct_loaded_image(image: bytes):
    """Legacy-named identity check for the decrypted PE file image.

    No loaded-image reconstruction occurs here. The raw PE section pointers
    remain authoritative; this function validates the authenticated input
    while preserving the original file bytes.
    """
    base,size,sections=mapped_sections(image)
    image_sha=digest(image)
    if image_sha==USA_PE_FILE_SHA256 and len(image)!=USA_MAPPED_SIZE:
        raise ValueError("authenticated USA PE file-image size mismatch")
    for required in (".text",".pdata"):
        _,data,_=sections[required]
        if not data:
            raise ValueError(f"mapped USA section is empty: {required}")
    return base,image,image_sha


def mapped_text(image: bytes):
    """Legacy name: return section-correct file-backed .text bytes."""
    base,size,sections=mapped_sections(image)
    mapped_base,mapped_image,mapped_sha=reconstruct_loaded_image(image)
    if mapped_base!=base or len(mapped_image)!=len(image):
        raise ValueError("restored mapped PE geometry differs from its headers")
    text_va,text,_=sections[".text"]
    return base,size,text,text_va


def parse_embedded_pdata(image: bytes):
    """Decode USA .pdata entries: BE start VA, packed length/prolog/flags."""
    _,_,sections=mapped_sections(image)
    pdata_va,raw,_=sections[".pdata"]
    if len(raw)%8: raise ValueError("PE file-image .pdata is not an 8-byte record array")
    rows=[]
    used=0
    for off in range(0,len(raw),8):
        start,packed=struct.unpack_from(">II",raw,off)
        if start==0 and packed==0:
            if any(raw[off:]): raise ValueError("nonzero bytes after .pdata terminator")
            break
        if start==0 or packed==0 or start&3: raise ValueError(f"invalid .pdata record at file offset 0x{off:X}")
        length_words=(packed>>8)&0x003fffff
        prolog_words=packed&0xff
        flags=packed>>30
        if length_words==0 or prolog_words>length_words: raise ValueError(f"invalid .pdata size/prolog at RVA 0x{off:X}")
        end=start+length_words*4
        if end>0x100000000 or end<=start: raise ValueError("embedded .pdata extent overflow")
        rows.append({"address":start,"end":end,"prolog_words":prolog_words,"flags":flags,
                     "classification":"special_helper" if flags in (0,2) else "ordinary"})
        used=off+8
    if not rows: raise ValueError("mapped .pdata contains no records")
    if used and any(raw[used:]): raise ValueError("unexpected .pdata trailing data")
    rows.sort(key=lambda x:x["address"])
    for a,b in zip(rows,rows[1:]):
        if b["address"]<a["end"]: raise ValueError("overlapping embedded .pdata intervals")
    return rows,pdata_va,raw,used


def parse_pdata(raw: bytes, expected_sha: str|None=None):
    if expected_sha and digest(raw)!=expected_sha: raise ValueError("PData SHA-256 mismatch")
    try: reader=csv.DictReader(raw.decode("utf-8-sig").splitlines())
    except UnicodeDecodeError as exc: raise ValueError("PData is not UTF-8 CSV") from exc
    required={"address","end","prolog_words","flags","classification"}
    if reader.fieldnames is None or not required.issubset(reader.fieldnames):
        raise ValueError("PData schema mismatch")
    rows=[]
    for line,row in enumerate(reader,start=2):
        try:
            start,end=int(row["address"]),int(row["end"])
            prolog,flags=int(row["prolog_words"]),int(row["flags"])
        except (TypeError,ValueError) as exc: raise ValueError(f"bad PData row {line}") from exc
        if start<=0 or end<=start or (start|end)&3 or prolog<0 or flags<0:
            raise ValueError(f"invalid PData interval/metadata on line {line}")
        rows.append({"address":start,"end":end,"prolog_words":prolog,
                     "flags":flags,"classification":row["classification"]})
    rows.sort(key=lambda x:x["address"])
    for a,b in zip(rows,rows[1:]):
        if b["address"]<a["end"]: raise ValueError("overlapping PData function intervals")
    return rows

def owner(rows,address):
    # Binary search over validated, sorted, non-overlapping half-open intervals.
    lo,hi=0,len(rows)
    while lo<hi:
        mid=(lo+hi)//2
        if rows[mid]["address"]<=address: lo=mid+1
        else: hi=mid
    idx=lo-1
    return rows[idx] if idx>=0 and address<rows[idx]["end"] else None

def decode_i_form_branch(word,pc):
    """Return (target, link) for PPC I-form branch; None for non-branch."""
    if word>>26!=18:return None
    disp=word&0x03fffffc
    if disp&0x02000000:disp-=0x04000000
    absolute=bool(word&2)
    target=disp if absolute else pc+disp
    return target&0xffffffff,bool(word&1)


def decode_bl(word,pc):
    decoded=decode_i_form_branch(word,pc)
    return decoded[0] if decoded is not None and decoded[1] else None

def scan_bl(text,text_va,targets):
    wanted=set(targets); out={x:[] for x in wanted}
    for off in range(0,len(text)&~3,4):
        target=decode_bl(struct.unpack_from(">I",text,off)[0],text_va+off)
        if target in wanted: out[target].append(text_va+off)
    return out

def scan_bl_edges(text,text_va):
    edges=[]
    for off in range(0,len(text)&~3,4):
        target=decode_bl(struct.unpack_from(">I",text,off)[0],text_va+off)
        if target is not None: edges.append((text_va+off,target))
    return edges


def audit_xdk_entry_specs(rows,text,text_va,specs=XDK_ENTRY_SPECS):
    """Verify XDK entry-kind claims against direct BL words and PData owners."""
    output=[]
    for spec in specs:
        address=spec["address"]
        row=owner(rows,address)
        offset=address-text_va
        entry_words=[]
        if 0<=offset<=len(text)-12 and not (offset&3):
            entry_words=[f"0x{struct.unpack_from('>I',text,offset+i*4)[0]:08X}"
                         for i in range(3)]
        callers=[]
        for lr,expected_owner in spec["direct_callers"]:
            pc=lr-4
            pc_offset=pc-text_va
            word=(struct.unpack_from('>I',text,pc_offset)[0]
                  if 0<=pc_offset<=len(text)-4 and not (pc_offset&3) else None)
            target=decode_bl(word,pc) if word is not None else None
            caller=owner(rows,pc)
            caller_start=caller["address"] if caller is not None else None
            callers.append({
                "return_address":f"0x{lr:08X}",
                "callsite":f"0x{pc:08X}",
                "instruction_word":None if word is None else f"0x{word:08X}",
                "decoded_target":None if target is None else f"0x{target:08X}",
                "caller_pdata_owner":None if caller is None else
                    f"0x{caller['address']:08X}..0x{caller['end']:08X}",
                "expected_caller_owner":f"0x{expected_owner:08X}",
                "verified":target==address and caller_start==expected_owner,
            })
        output.append({
            "address":f"0x{address:08X}",
            "kind":spec["kind"],
            "kind_name":spec["kind_name"],
            "pdata_owner":None if row is None else
                f"0x{row['address']:08X}..0x{row['end']:08X}",
            "entry_instruction_words":entry_words,
            "direct_bl_callers":callers,
            "all_direct_callers_verified":bool(callers) and all(x["verified"] for x in callers),
        })
    return output


def direct_bl_caller_owner_evidence(rows,callers):
    result=[]
    for callsite in callers:
        row=owner(rows,callsite)
        result.append({
            "callsite":f"0x{callsite:08X}",
            "caller_owner":None if row is None else
                f"0x{row['address']:08X}..0x{row['end']:08X}",
        })
    return result


def verify_expected_bl_edges(rows,text,text_va,expected=UP_EXPECTED_BL_EDGES):
    """Verify exact BL instruction words and, when supplied, destination PData ownership."""
    results=[]
    for edge_spec in expected:
        if len(edge_spec)==3:
            owner_start,callsite,target_expected=edge_spec
            target_owner_start=None
        elif len(edge_spec)==4:
            owner_start,callsite,target_expected,target_owner_start=edge_spec
        else:
            raise ValueError("Expected BL edge needs three or four fields")
        caller=owner(rows,callsite)
        target_owner=owner(rows,target_expected)
        offset=callsite-text_va
        word=(struct.unpack_from(">I",text,offset)[0]
              if 0<=offset<=len(text)-4 and not (offset&3) else None)
        target=decode_bl(word,callsite) if word is not None else None
        target_owner_matches=(target_owner_start is None or
                              (target_owner is not None and
                               target_owner["address"]==target_owner_start))
        results.append({
            "function_owner":f"0x{owner_start:08X}",
            "callsite":f"0x{callsite:08X}",
            "instruction_word":None if word is None else f"0x{word:08X}",
            "decoded_target":None if target is None else f"0x{target:08X}",
            "expected_target":f"0x{target_expected:08X}",
            "caller_pdata_owner":None if caller is None else
                f"0x{caller['address']:08X}..0x{caller['end']:08X}",
            "target_pdata_owner":None if target_owner is None else
                f"0x{target_owner['address']:08X}..0x{target_owner['end']:08X}",
            "expected_target_pdata_owner":None if target_owner_start is None else
                f"0x{target_owner_start:08X}",
            "verified":bool(caller and caller["address"]==owner_start and
                            target==target_expected and target_owner_matches),
        })
    return results


def verify_expected_non_bl_instructions(rows,text,text_va,
                                        expected=UP_EXPECTED_NON_BL_INSTRUCTIONS):
    """Verify exact in-function instruction words which must not be misread as BLs."""
    results=[]
    for owner_start,address,expected_word,description in expected:
        caller=owner(rows,address)
        offset=address-text_va
        word=(struct.unpack_from(">I",text,offset)[0]
              if 0<=offset<=len(text)-4 and not (offset&3) else None)
        branch=decode_i_form_branch(word,address) if word is not None else None
        results.append({
            "function_owner":f"0x{owner_start:08X}",
            "address":f"0x{address:08X}",
            "instruction_word":None if word is None else f"0x{word:08X}",
            "expected_instruction_word":f"0x{expected_word:08X}",
            "expected_disassembly":description,
            "decoded_direct_branch_target":None if branch is None else f"0x{branch[0]:08X}",
            "decoded_direct_branch_link":None if branch is None else branch[1],
            "caller_pdata_owner":None if caller is None else
                f"0x{caller['address']:08X}..0x{caller['end']:08X}",
            "verified":bool(caller and caller["address"]==owner_start and
                            word==expected_word and branch is None),
        })
    return results


def verify_eor_disputed_address_ownership(
    rows,text,text_va,specs=EOR_DISPUTED_ADDRESS_SPECS
):
    """Report exact bytes/PData owners without assigning speculative roles."""
    results=[]
    for address,expected_word,expected_owner_start,expected_owner_end in specs:
        offset=address-text_va
        word=(struct.unpack_from(">I",text,offset)[0]
              if 0<=offset<=len(text)-4 and not (offset&3) else None)
        row=owner(rows,address)
        actual_owner=(row["address"],row["end"]) if row is not None else None
        expected_owner=(expected_owner_start,expected_owner_end) if expected_owner_start is not None else None
        historical_match=(word==expected_word and actual_owner==expected_owner)
        results.append({
            "address":f"0x{address:08X}",
            "instruction_word":None if word is None else f"0x{word:08X}",
            "instruction_readable":word is not None,
            "expected_instruction_word":f"0x{expected_word:08X}",
            "instruction_matches":word==expected_word,
            "pdata_owner":None if row is None else
                f"0x{row['address']:08X}..0x{row['end']:08X}",
            "pdata_lookup_complete":True,
            "pdata_exact_start":row is not None and row["address"]==address,
            "expected_pdata_owner":None if expected_owner is None else
                f"0x{expected_owner[0]:08X}..0x{expected_owner[1]:08X}",
            "owner_matches":actual_owner==expected_owner,
            "matches_historical_expectation":historical_match,
            "observation_complete":word is not None,
        })
    historical_match_count=sum(item["matches_historical_expectation"] for item in results)
    return {
        "addresses":results,
        "historical_match_count":historical_match_count,
        "all_observations_complete":all(
            x["observation_complete"] and x["pdata_lookup_complete"]
            for x in results
        ),
        "semantic_role_assignment":"none",
        "boundary":"Instruction bytes and PData ownership only. These observations do not identify an allocator entry, indirect owner, ABI, or live call chain.",
    }


def audit(image,pdata_csv=None,expected_image=USA_MAPPED_SHA256,
          expected_pdata=USA_PDATA_SHA256):
    image_sha=digest(image)
    if expected_image and image_sha!=expected_image: raise ValueError("USA PE file-image SHA-256 mismatch")
    base,size,sections=mapped_sections(image)
    file_base,file_image,file_image_sha=reconstruct_loaded_image(image)
    if file_base!=base or len(file_image)!=len(image) or file_image_sha!=image_sha:
        raise ValueError("decrypted USA PE file-image identity/length changed")
    cylinder_initial_bits=None
    if base<=USA_CYLINDER_FINISH_GLOBAL_VA<=base+size-4:
        cylinder_initial_bits=read_pe_u32be(
            file_image,base,sections,USA_CYLINDER_FINISH_GLOBAL_VA)
    # The former RVA-direct global read is withdrawn; record only the
    # section-backed observation until its semantic role is re-audited.
    rows,pdata_va,pdata_section,pdata_used=parse_embedded_pdata(image)
    text_va,text,_=sections[".text"]
    xdk_candidate_graph=audit_xdk_entry_specs(rows,text,text_va)
    verified_xdk_kinds=sorted({x["kind"] for x in xdk_candidate_graph if x["all_direct_callers_verified"]})
    embedded_records_sha=digest(pdata_section[:pdata_used])
    csv_sha=None
    pdata_source="decrypted PE file-image .pdata"
    if pdata_csv is not None:
        if expected_pdata and digest(pdata_csv)!=expected_pdata: raise ValueError("PData CSV SHA-256 mismatch")
        csv_rows=parse_pdata(pdata_csv,None)
        if csv_rows!=rows: raise ValueError("external PData CSV differs from embedded USA .pdata")
        csv_sha=digest(pdata_csv)
        pdata_source="decrypted PE file-image .pdata + SHA-pinned external CSV parity"

    starts={row["address"] for row in rows}
    labels=[]
    for va in REPORTED_LABELS:
        row=owner(rows,va); off=va-text_va
        word=struct.unpack_from(">I",text,off)[0] if 0<=off<=len(text)-4 and not (off&3) else None
        branch=decode_i_form_branch(word,va) if word is not None else None
        labels.append({
            "address":f"0x{va:08X}","is_pdata_start":va in starts,
            "pdata_owner":None if row is None else {
                "start":f"0x{row['address']:08X}","end":f"0x{row['end']:08X}",
                "prolog_words":row["prolog_words"],"classification":row["classification"]},
            "instruction_word":None if word is None else f"0x{word:08X}",
            "instruction_is_blr":word==0x4e800020,
            "direct_branch_target":None if branch is None else f"0x{branch[0]:08X}",
            "direct_branch_link":None if branch is None else branch[1],
        })

    edges=scan_bl_edges(text,text_va)
    watched=(*WATCHED_STARTS,*UP_WATCHED_STARTS)
    callers={va:[] for va in watched}
    for pc,target in edges:
        if target in callers: callers[target].append(pc)

    def evidence(va):
        row=owner(rows,va)
        exact=row is not None and row["address"]==va
        off=va-text_va
        word=struct.unpack_from(">I",text,off)[0] if 0<=off<=len(text)-4 and not (off&3) else None
        outgoing=[]
        if exact:
            for pc,target in edges:
                if va<=pc<row["end"]:
                    target_owner=owner(rows,target)
                    outgoing.append({
                        "callsite":f"0x{pc:08X}","target":f"0x{target:08X}",
                        "target_pdata_owner":None if target_owner is None else
                            f"0x{target_owner['address']:08X}..0x{target_owner['end']:08X}",
                    })
        return {
            "function_start":f"0x{va:08X}","pdata_exact_start":exact,
            "pdata_owner":None if row is None else f"0x{row['address']:08X}..0x{row['end']:08X}",
            "entry_instruction_word":None if word is None else f"0x{word:08X}",
            "direct_bl_callers":[f"0x{x:08X}" for x in callers.get(va,[])],
            "direct_bl_caller_owners":direct_bl_caller_owner_evidence(
                rows,callers.get(va,[])),
            "direct_bl_caller_owner_count":len({
                row["address"] for row in (owner(rows,x) for x in callers.get(va,[]))
                if row is not None}),
            "direct_bl_targets":outgoing,
        }

    return {
        "schema":"hulk_usa_segment_manager_pdata_audit_v3",
        "pe_file_image_sha256":image_sha,
        "pe_file_image_bytes":len(image),
        "text_section_sha256":digest(text),
        "cylinder_finish_global_va":f"0x{USA_CYLINDER_FINISH_GLOBAL_VA:08X}",
        "cylinder_finish_global_initial_bits":None if cylinder_initial_bits is None else f"0x{cylinder_initial_bits:08X}",
        "pdata_source":pdata_source,
        "pdata_csv_sha256":csv_sha,
        "embedded_pdata_section_sha256":digest(pdata_section),
        "embedded_pdata_records_sha256":embedded_records_sha,
        "embedded_pdata_section_va":f"0x{pdata_va:08X}",
        "embedded_pdata_used_bytes":pdata_used,
        "image_base":f"0x{base:08X}","size_of_image":f"0x{size:X}",
        "text_va":f"0x{text_va:08X}","text_bytes":len(text),
        "pdata_function_count":len(rows),
        "reported_address_classification":labels,
        "watched_pdata_function_calls":[evidence(x) for x in WATCHED_STARTS],
        "up_related_function_graph":[evidence(x) for x in UP_WATCHED_STARTS],
        "eor_disputed_address_ownership":verify_eor_disputed_address_ownership(rows,text,text_va),
        "candidate_up_helper_bl_edges":verify_expected_bl_edges(rows,text,text_va),
        "candidate_up_helper_bl_edges_all_match":all(
            x["verified"] for x in verify_expected_bl_edges(rows,text,text_va)),
        "candidate_up_helper_non_bl_instructions":verify_expected_non_bl_instructions(rows,text,text_va),
        "candidate_up_helper_non_bl_instructions_all_match":all(
            x["verified"] for x in verify_expected_non_bl_instructions(rows,text,text_va)),
        "candidate_xdk_entry_graph":xdk_candidate_graph,
        "xdk_kind_coverage":{
            "enum":{str(k):v for k,v in XDK_KIND_ENUM.items()},
            "candidate_direct_bl_entry_kinds":sorted({x["kind"] for x in XDK_ENTRY_SPECS}),
            "observed_verified_candidate_kinds":verified_xdk_kinds,
            "not_yet_source_admitted_kinds":sorted(set(XDK_KIND_ENUM)-set(verified_xdk_kinds)),
        },
        "source_provenance_status":"LEGACY_RVA_DIRECT_PPC_EXPECTATIONS_WITHDRAWN_CP377",
        "scope":[
            "PData ownership and direct PPC I-form BL edges are recomputed from section-correct PE file bytes.",
            "PData records establish extents only; they do not certify semantic function names or ABI.",
            "Historical RVA-direct instruction expectations are comparison-only and are not source proof.",
            "XDK kind names follow the repository capture enum; direct-BL and PData joins remain candidate evidence only.",
            "No semantic API names or argument names are inferred from these addresses.",
            "Indirect bctrl routes, runtime object state, function-pointer initialization and ABI ownership remain unresolved.",
            "A PData table entry is function-boundary metadata, not a callsite or proof of runtime reachability.",
        ],
    }



def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--mapped-image",type=Path,required=True)
    ap.add_argument("--pdata",type=Path,
                    help="optional SHA-pinned owner-local PData CSV parity check")
    ap.add_argument("--output",type=Path)
    ap.add_argument("--allow-unpinned-inputs",action="store_true",
                    help="disable production SHA pins for synthetic fixtures only")
    args=ap.parse_args()
    report=audit(args.mapped_image.read_bytes(),
                 args.pdata.read_bytes() if args.pdata else None,
                 None if args.allow_unpinned_inputs else USA_MAPPED_SHA256,
                 None if args.allow_unpinned_inputs else USA_PDATA_SHA256)
    rendered=json.dumps(report,indent=2,sort_keys=True)+"\n"
    if args.output: args.output.write_text(rendered,encoding="utf-8")
    else: print(rendered,end="")

if __name__=="__main__": main()
