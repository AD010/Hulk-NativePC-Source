"""Original EoR Dataset envelope, including Xbox 64 KiB raw-Deflate chunks."""
import struct
import zlib

LIMIT=160<<20

def need(ok,msg):
    if not ok:raise ValueError(msg)

def decode(raw,endian,index,key):
    need(endian in ('<','>') and 14<=len(raw)<=LIMIT,'dataset extent')
    prefix=struct.unpack_from(endian+'I',raw)[0]
    need(raw[4:9]==(b'\0'*5 if endian=='<' else b'\x01\0\x01\0\0'),'dataset platform header')
    if endian=='<':need(prefix==0,'PC dataset prefix')
    else:
        need(13<=prefix<=len(raw),'Xbox dataset prefix')
        if prefix<len(raw):
            out=bytearray(raw[:prefix]);pos=prefix
            while pos<len(raw):
                need(pos+4<=len(raw),'chunk length extent')
                size,=struct.unpack_from('>I',raw,pos);pos+=4
                need(30<=size<=len(raw)-pos,'chunk extent')
                h=struct.unpack_from('<I5H3I2H',raw,pos)
                need(h[:7]==(0x04034b50,0,0,8,0,0,0) and h[7]==size-30 and 0<h[8]<=65536 and h[9:]==(0,0),'chunk header')
                d=zlib.decompressobj(-15);payload=d.decompress(raw[pos+30:pos+size],65537)
                need(len(payload)==h[8] and d.eof and not d.unused_data and not d.unconsumed_tail and len(out)+len(payload)<=LIMIT,'chunk decoded extent')
                out.extend(payload);pos+=size
            raw=out
    at=9
    def read(fmt):
        nonlocal at
        n=struct.calcsize(endian+fmt);need(at+n<=len(raw),'dataset field extent')
        v=struct.unpack_from(endian+fmt,raw,at);at+=n;return v
    def string():
        nonlocal at
        z=raw.find(b'\0',at,min(at+512,len(raw)))
        need(z>at and all(32<=v<127 for v in raw[at:z]),'dataset name')
        s=bytes(raw[at:z]);at=z+1;return s
    n,=read('I');need(n<=26,'group count');name=string();need(zlib.crc32(name.upper())==key,'dataset CRC')
    lookup={g.lower():g for g in index};seen=set();groups=[]
    for _ in range(n):
        label=string();group=lookup.get(label.decode('ascii').lower());need(group is not None and group not in seen,'dataset group identity');seen.add(group)
        count,=read('I');need(count<=len(index[group]),'embedded resource count');records=[];ids=set()
        for _ in range(count):
            rid,size,reserved=read('III');need(rid not in ids and rid in index[group] and index[group][rid][1]==size and size>0 and reserved==0 and at+size<=len(raw),'embedded resource identity/extent')
            ids.add(rid);records.append((rid,bytes(raw[at:at+size])));at+=size
        groups.append((label,group,records))
    need(at==len(raw),'dataset trailing bytes')
    return name,groups

def encode_pc(name,groups):
    out=bytearray(b'\0'*9+struct.pack('<I',len(groups))+name+b'\0')
    for label,group,records in groups:
        out.extend(label+b'\0'+struct.pack('<I',len(records)))
        for key,payload in records:
            out.extend(struct.pack('<III',key,len(payload),0));out.extend(payload)
    need(len(out)<=LIMIT,'encoded dataset extent');return bytes(out)
