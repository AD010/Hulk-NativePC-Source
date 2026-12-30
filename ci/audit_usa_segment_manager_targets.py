#!/usr/bin/env python3
"""Read-only USA PPC PData/function-boundary and direct-BL audit.

Requires owner-local mapped USA PE and PData as inputs. Emits metadata only;
never writes game bytes or uses address labels as semantic evidence.
"""
from __future__ import annotations
import argparse, csv, hashlib, json, struct
from pathlib import Path

USA_MAPPED_SHA256 = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
USA_PDATA_SHA256 = "155a0ff3489e7b7172798ec066e4e2e6de0f5933311b1a85575d14f55cd83a8a"
IMAGE_BASE = 0x82000000
MACHINE = 0x01F2
REPORTED_LABELS = (
    0x824D2EC8,0x824D30B0,0x824D31D0,0x824D34B8,0x824D38C0,
    0x824D41F0,0x824D4358,0x824D4598,0x824D4900,0x824D5798,0x824D6168,
)
WATCHED_STARTS = (
    0x824D2EA8,0x824D3088,0x824D3120,0x824D3490,0x824D3848,
    0x824D41E8,0x824D42B8,0x824D4380,0x824D43E8,0x824D4510,
    0x824D45B0,0x824D48D0,0x824D4938,0x824D5B28,0x824D6140,
    0x824D61B8,0x824D6220,0x824D6548,0x824D65E0,
)

def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()

def u16(data: bytes, off: int) -> int:
    if off < 0 or off+2 > len(data): raise ValueError("truncated PE16 field")
    return struct.unpack_from("<H",data,off)[0]

def u32(data: bytes, off: int) -> int:
    if off < 0 or off+4 > len(data): raise ValueError("truncated PE32 field")
    return struct.unpack_from("<I",data,off)[0]

def mapped_text(image: bytes):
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
    if base!=IMAGE_BASE or not 0<size<=len(image): raise ValueError("unexpected image base/size")
    table=opt+optional
    found=None
    for i in range(count):
        at=table+40*i
        if at+40>len(image): raise ValueError("truncated section table")
        if image[at:at+8].split(b"\0",1)[0]==b".text":
            va,extent=struct.unpack_from("<II",image,at+8)
            found=(va,extent); break
    if found is None: raise ValueError("missing .text")
    rva,extent=found
    if not rva or not extent or rva+extent>size: raise ValueError("invalid .text extent")
    text=image[rva:rva+extent]
    if len(text)!=extent: raise ValueError("truncated mapped .text")
    return base,size,text,base+rva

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

def decode_bl(word,pc):
    if word>>26!=18 or not word&1: return None
    disp=word&0x03fffffc
    if disp&0x02000000: disp-=0x04000000
    return (disp if (word>>1)&1 else pc+disp)&0xffffffff

def scan_bl(text,text_va,targets):
    wanted=set(targets); out={x:[] for x in wanted}
    for off in range(0,len(text)&~3,4):
        target=decode_bl(struct.unpack_from(">I",text,off)[0],text_va+off)
        if target in wanted: out[target].append(text_va+off)
    return out

def audit(image,pdata,expected_image=USA_MAPPED_SHA256,expected_pdata=USA_PDATA_SHA256):
    image_sha,pdata_sha=digest(image),digest(pdata)
    if expected_image and image_sha!=expected_image: raise ValueError("mapped USA image SHA-256 mismatch")
    rows=parse_pdata(pdata,expected_pdata)
    base,size,text,text_va=mapped_text(image)
    labels=[]
    starts={row["address"] for row in rows}
    for va in REPORTED_LABELS:
        row=owner(rows,va); off=va-text_va
        word=struct.unpack_from(">I",text,off)[0] if 0<=off<=len(text)-4 and off%4==0 else None
        labels.append({
            "address":f"0x{va:08X}","is_pdata_start":va in starts,
            "pdata_owner":None if row is None else {
                "start":f"0x{row['address']:08X}","end":f"0x{row['end']:08X}",
                "prolog_words":row["prolog_words"],"classification":row["classification"]},
            "instruction_word":None if word is None else f"0x{word:08X}",
            "instruction_is_blr":word==0x4E800020,
        })
    calls=scan_bl(text,text_va,WATCHED_STARTS)
    functions=[]
    for va in WATCHED_STARTS:
        row=owner(rows,va)
        functions.append({
            "function_start":f"0x{va:08X}",
            "pdata_exact_start":va in starts,
            "pdata_end":None if row is None else f"0x{row['end']:08X}",
            "direct_bl_callers":[f"0x{x:08X}" for x in calls[va]],
        })
    return {
        "schema":"hulk_usa_segment_manager_pdata_audit_v1",
        "mapped_image_sha256":image_sha,"pdata_sha256":pdata_sha,
        "image_base":f"0x{base:08X}","size_of_image":f"0x{size:X}",
        "text_va":f"0x{text_va:08X}","text_bytes":len(text),
        "pdata_function_count":len(rows),
        "reported_address_classification":labels,
        "watched_pdata_function_calls":functions,
        "scope":[
            "PData ownership and direct BL callsites only.",
            "No semantics are inferred from an address label alone.",
            "Indirect bctrl routes, function pointers, ABI arguments and runtime reachability require separate proof.",
            "This audit does not invalidate bounded instruction replay; it identifies entry-address/owner claims that need harness-source review.",
        ],
    }

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--mapped-image",type=Path,required=True)
    ap.add_argument("--pdata",type=Path,required=True)
    ap.add_argument("--output",type=Path)
    ap.add_argument("--allow-unpinned-inputs",action="store_true",
                    help="disable production SHA pins for synthetic fixtures only")
    args=ap.parse_args()
    report=audit(args.mapped_image.read_bytes(),args.pdata.read_bytes(),
                 None if args.allow_unpinned_inputs else USA_MAPPED_SHA256,
                 None if args.allow_unpinned_inputs else USA_PDATA_SHA256)
    rendered=json.dumps(report,indent=2,sort_keys=True)+"\n"
    if args.output: args.output.write_text(rendered,encoding="utf-8")
    else: print(rendered,end="")

if __name__=="__main__": main()
