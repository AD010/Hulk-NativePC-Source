#!/usr/bin/env python3
"""Generate USA class metadata from the decrypted PE file image using section raw offsets."""
import argparse,hashlib,re,struct,zlib
from dataclasses import dataclass
from pathlib import Path
BASE=0x82000000;SHA="aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29";TARGET=0x826CEFC0;COUNT=715
@dataclass(frozen=True)
class Section:
 name:str;vs:int;rva:int;raw_size:int;raw_ptr:int
 @property
 def virtual_end(self):return self.rva+(self.vs or self.raw_size)
 @property
 def file_end(self):return self.raw_ptr+self.raw_size
def section_virtual_offset(s,base,va,size=1):
 """Validate a VA range in a section's virtual extent, including zero-fill."""
 rva=va-base
 if size<=0 or rva<s.rva or rva+size>s.virtual_end:
  raise ValueError(f"VA 0x{va:08X} outside PE {s.name} virtual bytes")
 return rva-s.rva
def section_file_offset(s,base,va,size=1):
 within=section_virtual_offset(s,base,va,size)
 if within+size>s.raw_size:
  raise ValueError(f"VA 0x{va:08X} is not file-backed in {s.name}")
 offset=s.raw_ptr+within
 if offset+size>s.file_end:
  raise ValueError(f"VA 0x{va:08X} exceeds {s.name} raw file extent")
 return offset
class Pe:
 def __init__(self,data):
  if hashlib.sha256(data).hexdigest()!=SHA:raise ValueError("USA PE SHA mismatch")
  if data[:2]!=b"MZ":raise ValueError("missing MZ")
  pe=struct.unpack_from("<I",data,0x3C)[0]
  if data[pe:pe+4]!=b"PE\0\0":raise ValueError("bad PE signature")
  coff=pe+4;mach,n=struct.unpack_from("<HH",data,coff);optz=struct.unpack_from("<H",data,coff+16)[0];opt=coff+20
  if mach!=0x01F2 or struct.unpack_from("<H",data,opt)[0]!=0x10B:raise ValueError("not USA PE32 PPC")
  base=struct.unpack_from("<I",data,opt+28)[0];size=struct.unpack_from("<I",data,opt+56)[0]
  if base!=BASE or size!=0x140E200:raise ValueError("USA PE image base/size mismatch")
  secs={}
  for i in range(n):
   at=opt+optz+i*40;name=data[at:at+8].split(b"\0",1)[0].decode("ascii");vs,rv,rs,rp=struct.unpack_from("<IIII",data,at+8)
   if name in secs or rp+rs>len(data):raise ValueError("bad PE section "+name)
   secs[name]=Section(name,vs,rv,rs,rp)
  expected={".text":(0xBAF523,0x1B2000,0xBAF600,0x1A6600),".rdata":(0xC12DA,0x400,0xC1400,0x400),".xidata":(0xA1FC8,0x110000,0xA2000,0x104600),".data":(0x2E5F9C,0xE10000,0x3DC00,0xDFE000)}
  for k,v in expected.items():
   s=secs.get(k);got=None if s is None else (s.vs,s.rva,s.raw_size,s.raw_ptr)
   if got!=v:raise ValueError(f"section geometry changed: {k}={got}")
  self.data=data;self.base=base;self.sections=secs
 def sec(self,va):
  r=va-self.base
  for s in self.sections.values():
   if s.rva<=r<s.virtual_end:return s
  raise ValueError(f"VA 0x{va:08X} outside PE")
 def virtual_range(self,va,n=1,expected=None):
  s=self.sec(va)
  if expected and s.name!=expected:raise ValueError(f"VA 0x{va:08X} is in {s.name}, expected {expected}")
  section_virtual_offset(s,self.base,va,n)
  return s
 def offset(self,va,n=1,expected=None):
  s=self.sec(va)
  if expected and s.name!=expected:raise ValueError(f"VA 0x{va:08X} is in {s.name}, expected {expected}")
  o=section_file_offset(s,self.base,va,n)
  if o+n>len(self.data):raise ValueError("PE read past EOF")
  return o,s
 def read(self,va,n,expected=None):
  o,_=self.offset(va,n,expected);return self.data[o:o+n]
 def u32(self,va,expected=None):return struct.unpack(">I",self.read(va,4,expected))[0]
 def cstr(self,va,expected):
  o,s=self.offset(va,1,expected);e=self.data.find(b"\0",o,min(s.file_end,o+256))
  if e<0:raise ValueError("unterminated class name")
  v=self.data[o:e].decode("ascii")
  if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_:]*",v):raise ValueError("invalid class name")
  return v
def s16(x):return (x^0x8000)-0x8000
def bl(w,pc):
 if w>>26!=18 or not(w&1):return None
 d=w&0x03FFFFFC
 if d&0x02000000:d-=0x04000000
 return (d if w&2 else pc+d)&0xffffffff
def setup(pe,pc):
 seq=[]
 for d in range(4,161,4):
  w=pe.u32(pc-d,".text");op=w>>26;mov=(w&0xFC0007FF)==0x7C000378 and ((w>>21)&31)==((w>>11)&31)
  if op not in (14,15,24) and not mov:break
  seq.append(w)
 regs={}
 for w in reversed(seq):
  op=w>>26;rd=(w>>21)&31;ra=(w>>16)&31;imm=w&0xffff
  if op in(14,15):
   old=0 if ra==0 else regs.get(ra);regs[rd]=None if old is None else (old+(s16(imm)<<(16 if op==15 else 0)))&0xffffffff
  elif op==24:
   old=regs.get(rd);regs[ra]=None if old is None else old|imm
  else:regs[ra]=regs.get(rd)
 return regs
def scan(pe):
 s=pe.sections[".text"];start=pe.base+s.rva;raw=pe.data[s.raw_ptr:s.raw_ptr+s.raw_size];out=[]
 for off in range(0,len(raw)-3,4):
  pc=start+off;w=struct.unpack_from(">I",raw,off)[0]
  if bl(w,pc)!=TARGET:continue
  a=[setup(pe,pc).get(i) for i in range(3,10)]
  if any(x is None for x in a):raise ValueError(f"unresolved factory ABI 0x{pc:08X}")
  m,c0,c1,c2,f,n,p=map(int,a);name=pe.cstr(n,".rdata")
  out.append(dict(call=pc,meta=m,cbs=(c0,c1,c2),flags=f,nameva=n,crc=zlib.crc32(name.encode("ascii"))&0xffffffff,parent=p,name=name))
 return out
def validate(pe,rows):
 if len(rows)!=COUNT:raise ValueError(f"USA class registration count {len(rows)} != {COUNT}")
 names=set();metas=set();hashes=set();calls=set();by={}
 for r in rows:
  pe.offset(r["call"],4,".text");pe.offset(r["nameva"],1,".rdata")
  if (r["meta"]|r["parent"])&3:raise ValueError("class meta/parent not aligned in virtual .data")
  # These are runtime destination addresses, not source bytes to dereference.
  # A PE .data BSS tail is zero-filled by the loader and has no raw file offset.
  pe.virtual_range(r["meta"],4,".data");pe.virtual_range(r["parent"],4,".data")
  if r["name"] in names or r["meta"] in metas or r["crc"] in hashes or r["call"] in calls:raise ValueError("duplicate class identity")
  if not 0<=r["flags"]<=0xffff:raise ValueError("registration word overflow")
  for cb in r["cbs"]:
   if cb&3 or pe.sec(cb).name not in(".xidata",".text"):raise ValueError(f"bad PPC callback token 0x{cb:08X}")
   pe.offset(cb,1)
  names.add(r["name"]);metas.add(r["meta"]);hashes.add(r["crc"]);calls.add(r["call"]);by[r["meta"]]=r
 roots=[r for r in rows if r["meta"]==r["parent"]]
 if len(roots)!=1 or roots[0]["name"]!="EStorable":raise ValueError("expected one EStorable root")
 for r in rows:
  if r["parent"] not in by:raise ValueError("unresolved parent")
  cur=r;seen=set()
  while cur["meta"]!=cur["parent"]:
   if cur["meta"] in seen:raise ValueError("class parent cycle")
   seen.add(cur["meta"]);cur=by[cur["parent"]]
   if len(seen)>len(rows):raise ValueError("parent traversal overflow")
def render(rows):
 out=[]
 for r in rows:
  a,b,c=r["cbs"]
  out.append(f'    {{0x{r["call"]:08X}u, 0x{r["meta"]:08X}u, {{0x{a:08X}u, 0x{b:08X}u, 0x{c:08X}u}}, {r["flags"]}u, 0x{r["nameva"]:08X}u, 0x{r["crc"]:08X}u, 0x{r["parent"]:08X}u, "{r["name"]}"}},')
 return "\n".join(out)+"\n"
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--mapped-image",type=Path,required=True);ap.add_argument("--output",type=Path,required=True);a=ap.parse_args()
 pe=Pe(a.mapped_image.read_bytes());rows=scan(pe);validate(pe,rows);a.output.parent.mkdir(parents=True,exist_ok=True)
 a.output.write_text(render(rows),encoding="utf-8",newline="\n");print(f"PASS: {len(rows)} USA registrations; EStorable root; parent graph closed")
if __name__=="__main__":main()
