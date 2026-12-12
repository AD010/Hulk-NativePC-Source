#!/usr/bin/env python3
"""Dependency-free static RTTI/code-signature audit for retail PC HULK.EXE."""
from __future__ import annotations
import argparse, hashlib, json, struct
from pathlib import Path

SHA256 = "6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233"
IMAGE_BASE = 0x400000
CLASSES = {
  0x81B450: (".?AVhkThreadMemory@@", 0, [0x664150,0x6641A0,0x663A50,0x663D40,0x6641D0,0x663FA0,0x664070]),
  0x81B99C: (".?AVhkFreeListMemory@@", 0, [0x667310,0x6664E0,0x666640,0x666460,0x6665E0,0x6667C0,0x6669B0,0x6666F0,0x666AC0,0x666750,0x666260,0x666B20,0x666CC0,0x666280,0x666240,0x666200,0x4C9D90]),
  0x81B988: (".?AVhkFreeListMemory@@", 0xA18, [0x667300,0x666190,0x6661D0]),
  0x81BA48: (".?AVhkFixedMemoryBlockServer@@", 0, [0x667330,0x667510,0x667350,0x667370,0x6673E0]),
}
THRESHOLDS = [8,16,32,48,64,96,128,160,192,256,320,512,1024,2048,4096,8192]

class AuditError(RuntimeError): pass

class PE32:
    def __init__(self, path: Path):
        self.path=path; self.data=path.read_bytes()
        require(hashlib.sha256(self.data).hexdigest()==SHA256, "wrong original PC EXE SHA-256")
        require(self.data[:2]==b"MZ", "missing MZ")
        peoff=self.u32off(0x3C); require(self.data[peoff:peoff+4]==b"PE\0\0", "missing PE signature")
        coff=peoff+4; machine,nsec,_,_,_,optsz,_=struct.unpack_from("<HHIIIHH",self.data,coff)
        require(machine==0x14C, f"not I386: {machine:#x}")
        opt=coff+20; require(self.u16off(opt)==0x10B, "not PE32")
        self.image_base=self.u32off(opt+28); require(self.image_base==IMAGE_BASE, "unexpected image base")
        sec=opt+optsz; self.sections=[]
        for i in range(nsec):
            at=sec+i*40; name=self.data[at:at+8].rstrip(b"\0").decode("ascii","replace")
            vs,va,rs,rp=struct.unpack_from("<IIII",self.data,at+8)
            self.sections.append((name,va,max(vs,rs),rp,rs))
    def u16off(self, o): return struct.unpack_from("<H",self.data,o)[0]
    def u32off(self, o): return struct.unpack_from("<I",self.data,o)[0]
    def off(self, va):
        rva=va-self.image_base
        for _,va0,size,rp,rs in self.sections:
            if va0<=rva<va0+size:
                delta=rva-va0; require(delta<rs, f"VA {va:#x} is zero-fill")
                result=rp+delta; require(result<len(self.data), f"VA {va:#x} outside file")
                return result
        raise AuditError(f"unmapped VA {va:#x}")
    def u32(self, va): return self.u32off(self.off(va))
    def bytes_at(self, va, n):
        off=self.off(va); result=self.data[off:off+n]; require(len(result)==n, f"short read at {va:#x}"); return result
    def cstr(self, va): return self.data[self.off(va):self.off(va)+512].split(b"\0",1)[0].decode("ascii","replace")
    def rtti(self, vtable, count):
        col=self.u32(vtable-4)
        sig,offset,cd,type_desc,chd=struct.unpack_from("<IIIII",self.data,self.off(col))
        name=self.cstr(type_desc+8)
        _,_,nbase,arr=struct.unpack_from("<IIII",self.data,self.off(chd)); bases=[]
        require(nbase<32, "unreasonable RTTI base count")
        for i in range(nbase):
            bcd=self.u32(arr+i*4); td=self.u32(bcd); contained=self.u32(bcd+4)
            mdisp,pdisp,vdisp,attr=struct.unpack_from("<iiiI",self.data,self.off(bcd+8))
            bases.append({"name":self.cstr(td+8),"contained":contained,"mdisp":mdisp,"pdisp":pdisp,"vdisp":vdisp,"attributes":attr})
        return {"vtable":hex(vtable),"col":hex(col),"col_signature":sig,"subject_offset":offset,"type":name,"class_hierarchy":bases,"methods":[self.u32(vtable+i*4) for i in range(count)]}

def require(ok,msg):
    if not ok: raise AuditError(msg)

def audit(path:Path):
    pe=PE32(path); classes=[]
    for vt,(name,suboff,methods) in CLASSES.items():
        r=pe.rtti(vt,len(methods))
        require(r["type"]==name and r["subject_offset"]==suboff, f"RTTI mismatch at {vt:#x}")
        require(r["methods"]==methods, f"vtable method list mismatch at {vt:#x}")
        classes.append(r)
    fl=next(x for x in classes if x["vtable"]==hex(0x81B99C))
    require([(x["name"],x["mdisp"]) for x in fl["class_hierarchy"]]==[
      (".?AVhkFreeListMemory@@",0),(".?AVhkMemory@@",0),(".?AVhkLargeBlockLimitedMemoryListener@@",0xA18)],"hkFreeListMemory inheritance mismatch")
    fixed=next(x for x in classes if x["vtable"]==hex(0x81BA48))
    require([(x["name"],x["mdisp"]) for x in fixed["class_hierarchy"]]==[
      (".?AVhkFixedMemoryBlockServer@@",0),(".?AVhkMemoryBlockServer@@",0)],"fixed-block-server inheritance mismatch")
    sigs={
      "thread ctor vtable":(0x663A93,"c70350b48100"),
      "freelist ctor bases":(0x667095,"8dae180a0000c7069cb98100c7450088b98100"),
      "fixed block size":(0x667488,"c7400400800000"),
      "bootstrap fixed-server allocation":(0x5AAC11,"6a18ff1544638600"),
      "bootstrap freelist allocation":(0x5AAC3C,"5368380c0000"),
      "bootstrap thread-memory allocation":(0x5AAC87,"536830030000"),
      "global backend setter":(0x6638CC,"893514518e00"),
      "ThreadMemory large request boundary":(0x663ED0,"8b4424043d00200000"),
      "FreeListMemory small/large boundary":(0x666479,"3d00020000"),
      "FreeListMemory region route":(0x6664B8,"508d8e540a0000e83c6b0000"),
      "TLS lookup call-site":(0x664018,"a118518e0050ff15c4c17c00"),
      "cache policy false":(0x4C9D90,"32c0c3"),
    }
    checks=[]
    for label,(va,h) in sigs.items():
        raw=bytes.fromhex(h); require(pe.bytes_at(va,len(raw))==raw, f"code signature mismatch: {label} at {va:#x}")
        checks.append({"name":label,"va":hex(va),"bytes":h})
    strings=[b".\\Memory\\hkThreadMemory.cpp",b"You need to call hkThreadMemory::setStackArea()",b".?AVhkThreadMemory@@",b".?AVhkFreeListMemory@@",b".?AVhkLargeBlockLimitedMemoryListener@@",b".?AVhkFixedMemoryBlockServer@@"]
    for s in strings: require(s in pe.data, f"missing pinned string {s!r}")
    code=pe.bytes_at(0x663B00,0xF7); decoded=[]; i=0
    while i<len(code)-2:
        if code[i:i+2]==b"\x83\xf9": decoded.append(code[i+2]); i+=3
        elif code[i:i+2]==b"\x81\xf9" and i+6<=len(code): decoded.append(struct.unpack_from("<I",code,i+2)[0]); i+=6
        else: i+=1
    require(decoded==THRESHOLDS,f"size class thresholds mismatch: {decoded}")
    return {"format":"HulkPC-hkMemory-static-audit-v1","exe_sha256":SHA256,"machine":"I386","image_base":hex(pe.image_base),"classes":classes,"code_signatures":checks,"verified_strings":[x.decode("ascii") for x in strings],"thread_memory_size_classes":decoded,"confirmed":{"hkThreadMemory_ctor":"0x663A90","hkThreadMemory_size":"0x330","hkFreeListMemory_ctor":"0x667080","hkFreeListMemory_size":"0xC38","hkFreeListMemory_listener_base_offset":"0xA18","hkFreeListMemory_global_slot":"0x8E5114","hkFixedMemoryBlockServer_ctor":"0x667460","hkFixedMemoryBlockServer_size":"0x18","fixed_block_granularity":"0x8000","thread_local_cache_threshold":16,"thread_local_large_request_cutoff":"0x2000","freelist_small_block_cutoff":"0x200","TLS_index_global":"0x8E5118"},"scope":"static PE32/RTTI/signature proof only; live allocation/free is covered by the separate Unicorn replay"}

def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument("--exe",type=Path,required=True); p.add_argument("--output",type=Path)
    a=p.parse_args(); result=audit(a.exe); out=json.dumps(result,indent=2)+"\n"
    if a.output: a.output.write_text(out,encoding="utf-8")
    print(out,end="")
if __name__=="__main__":
    try: main()
    except (AuditError,OSError,struct.error) as e: raise SystemExit(f"AUDIT FAILED: {e}")
