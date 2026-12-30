#!/usr/bin/env python3
"""Read-only USA PPC PData/function-boundary and direct-BL audit.

The mapped PE contains its own .pdata function-range records. An external,
SHA-pinned PData CSV is optional and must exactly match the embedded records.
The audit emits metadata only; it never writes game bytes.
"""
from __future__ import annotations
import argparse, csv, hashlib, json, struct
from pathlib import Path

USA_MAPPED_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
USA_LOADED_IMAGE_SHA256 = "26a3e4fdf913e09c0b58b847b9104e6a3a3bf769ab7d7374d1812b4924952e05"
USA_CYLINDER_FINISH_GLOBAL_VA = 0x82E28F90
USA_CYLINDER_FINISH_GLOBAL_INITIAL_BITS = 0x82004048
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
# Bounded UP/command-buffer candidate functions; these are investigation
# targets, not asserted public XDK API names.
UP_WATCHED_STARTS = (
    0x826763C8,0x8288D458,0x8288D908,0x8288D950,
    0x8288DE90,0x8288DF30,0x8288E318,0x82891C38,0x82891E28,
)
# The exact on-disk PE section bytes are addressed through PointerToRawData.
# Within DE90's PData interval, the authenticated USA .text contains one BL:
#   DE90 (0x48003F99) -> 82891E28, an interior instruction in owner 82891C38.
# The three previously misclassified sites are ordinary ADDI/LI instructions.
UP_EXPECTED_BL_EDGES = (
    (0x8288DE90,0x8288DE90,0x82891E28,0x82891C38),
)
UP_EXPECTED_NON_BL_INSTRUCTIONS = (
    (0x8288DE90,0x8288DED4,0x38FE0014,"addi r7,r30,0x14"),
    (0x8288DE90,0x8288DEF0,0x390B0200,"addi r8,r11,0x200"),
    (0x8288DE90,0x8288DF1C,0x3B000013,"li r24,0x13"),
)
# Instruction-level USA EoR heap entry candidates. PData intervals are not a
# complete function catalogue for this image: these entries have real PPC
# prologues and recovered callsites even where PData does not start exactly
# at the entry. Names are bounded roles from caller/register evidence, not
# symbols recovered from the binary.
EOR_HEAP_ENTRY_SPECS = (
    {
        "role":"manager_constructor_candidate", "entry":0x824D4900,
        "instructions":(
            (0x824D4900,0x7D8802A6,"mflr r12"),
            (0x824D4904,0x4826E8C9,"bl 0x827431CC"),
            (0x824D4908,0x3BE1FEF0,"addi r31,r1,-0x110"),
            (0x824D490C,0x9421FEF0,"stwu r1,-0x110(r1)"),
            (0x824D4910,0x7C781B78,"mr r24,r3"),
            (0x824D4918,0x7C992378,"mr r25,r4"),
        ),
        "callers":((0x824D2A5C,0x824D4900),(0x824D701C,0x824D4900)),
    },
    {
        "role":"user_block_allocate_candidate", "entry":0x824D5798,
        "instructions":(
            (0x824D5798,0x7D8802A6,"mflr r12"),
            (0x824D579C,0x4826DA29,"bl 0x827431C4"),
            (0x824D57A0,0x3BE1FEB0,"addi r31,r1,-0x150"),
            (0x824D57A4,0x9421FEB0,"stwu r1,-0x150(r1)"),
            (0x824D57A8,0x7C7D1B78,"mr r29,r3"),
            (0x824D57AC,0x7C952378,"mr r21,r4"),
            (0x824D57B0,0x7CB62B78,"mr r22,r5"),
        ),
        # No direct BL caller was found. This does not rule out bctrl,
        # vtable, import or table-driven dispatch; that owner remains open.
        "callers":(),
    },
    {
        "role":"user_block_free_candidate", "entry":0x824D6168,
        "instructions":(
            (0x824D6168,0x7D8802A6,"mflr r12"),
            (0x824D616C,0x4826D071,"bl 0x827431DC"),
            (0x824D6170,0x3BE1FF50,"addi r31,r1,-0xB0"),
            (0x824D6174,0x9421FF50,"stwu r1,-0xB0(r1)"),
            (0x824D6178,0x7C7E1B78,"mr r30,r3"),
            (0x824D617C,0x7C9C2378,"mr r28,r4"),
            (0x824D6180,0x7CBD2B78,"mr r29,r5"),
        ),
        "callers":((0x824D6EB8,0x824D6168),(0x82748530,0x824D6168),
                   (0x8276A1A4,0x824D6168),(0x828B8E80,0x824D6168)),
    },
    {
        "role":"segment_decommit_candidate", "entry":0x824D4598,
        "instructions":(
            (0x824D4598,0x7D8802A6,"mflr r12"),
            (0x824D459C,0x4826EC29,"bl 0x827431C4"),
            (0x824D45A0,0x9421FF30,"stwu r1,-0xD0(r1)"),
            (0x824D45A4,0x7C7D1B78,"mr r29,r3"),
            (0x824D45A8,0x7C9F2378,"mr r31,r4"),
            (0x824D45AC,0x7CB82B78,"mr r24,r5"),
        ),
        "callers":((0x824D62D8,0x824D4598),(0x824D658C,0x824D4598)),
    },
)
EOR_HEAP_SUPPORT_INSTRUCTIONS = (
    (0x824D29D0,0x3FC00010,"lis r30,0x10 (fresh constructor reserve hint)"),
    (0x824D2A44,0x39010050,"addi r8,r1,0x50 (constructor configuration)"),
    (0x824D2A48,0x38E00000,"li r7,0"),
    (0x824D2A4C,0x38C01000,"li r6,0x1000"),
    (0x824D2A50,0x7FC5F378,"mr r5,r30"),
    (0x824D2A54,0x38800000,"li r4,0"),
    (0x824D2A58,0x38600002,"li r3,2"),
    (0x824D2A5C,0x48001EA5,"bl 0x824D4900"),
    (0x824D4370,0x3B600040,"li r27,0x40 (64 segment slots)"),
    (0x824D438C,0x395E0018,"addi r10,r30,0x18"),
    (0x824D4390,0x554A103A,"slwi r10,r10,2"),
    (0x824D4394,0x7C8AF82E,"lwzx r4,r10,r31"),
)

# Exact XDK capture-kind mapping from eor_xdk_draw_capture.h. The
# return-address/caller-owner pairs below are verified against mapped PPC BL
# instructions and the embedded USA .pdata table.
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

def mapped_sections(image: bytes):
    """Read PE file-backed sections via PointerToRawData, not their loaded RVAs."""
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
    if base!=IMAGE_BASE or not 0<size<=0xFFFFFFFF:
        raise ValueError("unexpected image base/size")
    table=opt+optional
    sections={}
    for i in range(count):
        at=table+40*i
        if at+40>len(image): raise ValueError("truncated PE section table")
        name=image[at:at+8].split(b"\0",1)[0].decode("ascii","strict")
        virtual_size,rva,raw_size,raw_ptr=struct.unpack_from("<IIII",image,at+8)
        extent=virtual_size or raw_size
        if not rva or not extent or rva+extent>size:
            raise ValueError(f"invalid PE virtual section extent: {name}")
        if name in sections: raise ValueError(f"duplicate section: {name}")
        file_extent=min(extent,raw_size)
        if file_extent and (not raw_ptr or raw_ptr>len(image) or
                            file_extent>len(image)-raw_ptr):
            raise ValueError(f"invalid PE raw section extent: {name}")
        sections[name]={"rva":rva,"size":extent,"raw_size":raw_size,
                        "raw_ptr":raw_ptr,"file_size":file_extent}
    for required in (".text",".pdata"):
        if required not in sections: raise ValueError(f"missing PE {required} section")
    result={}
    for name,record in sections.items():
        raw_ptr,file_extent=record["raw_ptr"],record["file_size"]
        data=image[raw_ptr:raw_ptr+file_extent] if file_extent else b""
        if len(data)!=file_extent: raise ValueError(f"truncated PE raw section: {name}")
        result[name]=(base+record["rva"],data,record)
    return base,size,result


def reconstruct_loaded_image(image: bytes):
    """Rebuild loaded PE memory from on-disk raw section offsets.

    mapped_text() must read bytes at PointerToRawData. A guest interpreter,
    however, indexes code by VA - ImageBase and therefore needs sections copied
    to VirtualAddress first. This helper does that reconstruction explicitly.
    """
    base,size,sections=mapped_sections(image)
    pe=u32(image,0x3c)
    coff=pe+4
    optional=coff+20
    headers_size=u32(image,optional+60)
    if headers_size<optional or headers_size>len(image) or headers_size>size:
        raise ValueError("invalid PE SizeOfHeaders")
    table=optional+u16(image,coff+16)
    count=u16(image,coff+2)
    if table+count*40>headers_size:
        raise ValueError("PE section table exceeds SizeOfHeaders")
    loaded=bytearray(size)
    loaded[:headers_size]=image[:headers_size]
    spans=[]
    for name,(_,data,record) in sections.items():
        start=record["rva"]
        extent=record["size"]
        end=start+extent
        if start<headers_size or end>size:
            raise ValueError(f"loaded PE section exceeds image/header bounds: {name}")
        spans.append((start,end,name))
        if data:
            loaded[start:start+len(data)]=data
    spans.sort()
    for previous,current in zip(spans,spans[1:]):
        if current[0]<previous[1]:
            raise ValueError(f"overlapping loaded PE sections: {previous[2]} / {current[2]}")
    result=bytes(loaded)
    loaded_sha=digest(result)
    if digest(image)==USA_MAPPED_SHA256 and loaded_sha!=USA_LOADED_IMAGE_SHA256:
        raise ValueError("USA loaded-image reconstruction SHA-256 mismatch")
    return base,result,loaded_sha


def read_loaded_u32be(loaded_image: bytes,image_base: int,va: int) -> int:
    """Read a BE word from a reconstructed loaded-image VA."""
    offset=va-image_base
    if offset<0 or offset>len(loaded_image)-4:
        raise ValueError("loaded-image VA is outside the mapped image")
    return struct.unpack_from(">I",loaded_image,offset)[0]


def mapped_text(image: bytes):
    base,size,sections=mapped_sections(image)
    loaded_base,loaded_image,loaded_image_sha=reconstruct_loaded_image(image)
    if loaded_base!=base or len(loaded_image)!=size:
        raise ValueError("loaded PE image geometry differs from raw PE headers")
    text_va,text,_=sections[".text"]
    return base,size,text,text_va


def parse_embedded_pdata(image: bytes):
    """Decode USA .pdata entries: BE start VA, packed length/prolog/flags."""
    _,_,sections=mapped_sections(image)
    pdata_va,raw,_=sections[".pdata"]
    if len(raw)%8: raise ValueError("mapped .pdata is not an 8-byte record array")
    rows=[]
    used=0
    for off in range(0,len(raw),8):
        start,packed=struct.unpack_from(">II",raw,off)
        if start==0 and packed==0:
            if any(raw[off:]): raise ValueError("nonzero bytes after .pdata terminator")
            break
        if start==0 or packed==0 or start&3: raise ValueError(f"invalid .pdata record at RVA 0x{off:X}")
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


def verify_eor_heap_entry_specs(rows,text,text_va,
                               specs=EOR_HEAP_ENTRY_SPECS,
                               support=EOR_HEAP_SUPPORT_INSTRUCTIONS):
    """Pin recovered sub-PData entry prologues and direct caller instructions."""
    results=[]
    for spec in specs:
        instructions=[]
        for address,expected_word,description in spec["instructions"]:
            offset=address-text_va
            word=(struct.unpack_from(">I",text,offset)[0]
                  if 0<=offset<=len(text)-4 and not (offset&3) else None)
            instructions.append({
                "address":f"0x{address:08X}",
                "instruction_word":None if word is None else f"0x{word:08X}",
                "expected_instruction_word":f"0x{expected_word:08X}",
                "description":description,
                "verified":word==expected_word,
            })
        callers=[]
        for callsite,target_expected in spec["callers"]:
            offset=callsite-text_va
            word=(struct.unpack_from(">I",text,offset)[0]
                  if 0<=offset<=len(text)-4 and not (offset&3) else None)
            target=decode_bl(word,callsite) if word is not None else None
            caller=owner(rows,callsite)
            callers.append({
                "callsite":f"0x{callsite:08X}",
                "instruction_word":None if word is None else f"0x{word:08X}",
                "decoded_target":None if target is None else f"0x{target:08X}",
                "expected_target":f"0x{target_expected:08X}",
                "caller_pdata_owner":None if caller is None else
                    f"0x{caller['address']:08X}..0x{caller['end']:08X}",
                "verified":target==target_expected,
            })
        entry=spec["entry"]
        containing=owner(rows,entry)
        results.append({
            "role":spec["role"],
            "entry":f"0x{entry:08X}",
            "pdata_owner":None if containing is None else
                f"0x{containing['address']:08X}..0x{containing['end']:08X}",
            "entry_instruction_word":instructions[0]["instruction_word"],
            "instructions":instructions,
            "all_entry_instructions_verified":all(x["verified"] for x in instructions),
            "direct_bl_callers":callers,
            "all_expected_direct_bl_callers_verified":all(x["verified"] for x in callers),
            "direct_bl_caller_count_expected":len(spec["callers"]),
            "verified":all(x["verified"] for x in instructions) and
                       all(x["verified"] for x in callers),
        })
    support_results=[]
    for address,expected_word,description in support:
        offset=address-text_va
        word=(struct.unpack_from(">I",text,offset)[0]
              if 0<=offset<=len(text)-4 and not (offset&3) else None)
        support_results.append({
            "address":f"0x{address:08X}",
            "instruction_word":None if word is None else f"0x{word:08X}",
            "expected_instruction_word":f"0x{expected_word:08X}",
            "description":description,
            "verified":word==expected_word,
        })
    return {
        "entries":results,
        "all_entries_verified":all(x["verified"] for x in results),
        "support_instructions":support_results,
        "all_support_instructions_verified":all(x["verified"] for x in support_results),
        "boundary":"Entry/prologue and direct-call evidence only; indirect allocation dispatch, full object lifetime, concurrency and Windows VM semantics remain unresolved.",
    }


def audit(image,pdata_csv=None,expected_image=USA_MAPPED_SHA256,
          expected_pdata=USA_PDATA_SHA256):
    image_sha=digest(image)
    if expected_image and image_sha!=expected_image: raise ValueError("mapped USA image SHA-256 mismatch")
    base,size,sections=mapped_sections(image)
    loaded_base,loaded_image,loaded_image_sha=reconstruct_loaded_image(image)
    if loaded_base!=base or len(loaded_image)!=size:
        raise ValueError("loaded PE image geometry differs from raw PE headers")
    cylinder_initial_bits=None
    if base<=USA_CYLINDER_FINISH_GLOBAL_VA<=base+size-4:
        cylinder_initial_bits=read_loaded_u32be(
            loaded_image,base,USA_CYLINDER_FINISH_GLOBAL_VA)
    if image_sha==USA_MAPPED_SHA256 and cylinder_initial_bits!=USA_CYLINDER_FINISH_GLOBAL_INITIAL_BITS:
        raise ValueError("USA cylinder finish global initial word differs from the loaded PE")
    text_va,text,_=sections[".text"]
    rows,pdata_va,pdata_section,pdata_used=parse_embedded_pdata(image)
    embedded_records_sha=digest(pdata_section[:pdata_used])
    csv_sha=None
    pdata_source="mapped PE .pdata"
    if pdata_csv is not None:
        if expected_pdata and digest(pdata_csv)!=expected_pdata: raise ValueError("PData CSV SHA-256 mismatch")
        csv_rows=parse_pdata(pdata_csv,None)
        if csv_rows!=rows: raise ValueError("external PData CSV differs from embedded USA .pdata")
        csv_sha=digest(pdata_csv)
        pdata_source="mapped PE .pdata + SHA-pinned external CSV parity"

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
    watched=(*WATCHED_STARTS,*UP_WATCHED_STARTS,*(x["entry"] for x in EOR_HEAP_ENTRY_SPECS))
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
        "schema":"hulk_usa_segment_manager_pdata_audit_v2",
        "mapped_image_sha256":image_sha,
        "loaded_image_sha256":loaded_image_sha,
        "loaded_image_bytes":len(loaded_image),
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
        "eor_allocator_entry_graph":[evidence(x["entry"]) for x in EOR_HEAP_ENTRY_SPECS],
        "verified_eor_heap_entry_specs":verify_eor_heap_entry_specs(rows,text,text_va),
        "verified_up_helper_bl_edges":verify_expected_bl_edges(rows,text,text_va),
        "verified_up_helper_bl_edges_all_match":all(
            x["verified"] for x in verify_expected_bl_edges(rows,text,text_va)),
        "verified_up_helper_non_bl_instructions":verify_expected_non_bl_instructions(rows,text,text_va),
        "verified_up_helper_non_bl_instructions_all_match":all(
            x["verified"] for x in verify_expected_non_bl_instructions(rows,text,text_va)),
        "confirmed_xdk_entry_graph":audit_xdk_entry_specs(rows,text,text_va),
        "xdk_kind_coverage":{
            "enum":{str(k):v for k,v in XDK_KIND_ENUM.items()},
            "verified_direct_bl_entry_kinds":sorted({x["kind"] for x in XDK_ENTRY_SPECS}),
            "not_yet_mapped_to_a_verified_direct_bl_entry":sorted(
                set(XDK_KIND_ENUM)-{x["kind"] for x in XDK_ENTRY_SPECS}),
        },
        "scope":[
            "PData ownership and direct PPC I-form BL edges only.",
            "XDK kind names follow the repository capture enum; caller links are checked against mapped BL instructions and PData owners.",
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
