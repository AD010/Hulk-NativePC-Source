"""Replace selected QuickData records in original PC Dataset envelopes.

Only exact old record bytes may be replaced. Preserve all other embedded
payloads and ordering, use the original little-endian record framing.
This is offline serialization, not validation of live resource lifetimes.
"""
import struct
import zlib
from collections import Counter

LIMIT=160<<20

def require(ok, reason):
    if not ok: raise ValueError(reason)


def parse_dataset(raw,index,key):
    require(14<=len(raw)<=LIMIT and raw[:9]==bytes(9),'PC dataset header')
    at=9
    def u32():
        nonlocal at
        require(at+4<=len(raw),'dataset field extent')
        v=struct.unpack_from('<I',raw,at)[0];at+=4;return v
    def string():
        nonlocal at
        z=raw.find(b'\0',at,min(at+512,len(raw)))
        require(z>at and all(32<=x<127 for x in raw[at:z]),'dataset name')
        s=raw[at:z];at=z+1;return s
    count=u32();name=string()
    require(count<=26 and zlib.crc32(name.upper())==key,'dataset identity')
    lookup={g.lower():g for g in index};seen=set();records=[]
    for _ in range(count):
        label=string();group=lookup.get(label.decode('ascii').lower())
        require(group is not None and group not in seen,'dataset group identity');seen.add(group)
        num=u32();require(num<=len(index[group]),'dataset group count');ids=set()
        for _ in range(num):
            header=at;rid,size,reserved=u32(),u32(),u32()
            require(rid in index[group] and rid not in ids and index[group][rid][1]==size and
                    size>0 and reserved==0 and at+size<=len(raw),'embedded resource identity/extent')
            ids.add(rid);records.append((group,rid,header,at,size));at+=size
    require(at==len(raw),'dataset trailing bytes')
    return records


def replace_dataset(raw,key,old_index,new_index,replacements):
    """Return new envelope and occurrence counts, or reject entire update.

    replacements maps QuickData ID to (exact old bytes, exact new bytes).
    All non-selected records are required to match new_index extents as well.
    """
    old_records=parse_dataset(raw,old_index,key)
    changed=Counter();out=bytearray();cursor=0
    for group,rid,header,at,size in old_records:
        if group!='QuickDatas' or rid not in replacements:continue
        old,new=replacements[rid]
        require(old!=new and bool(new) and raw[at:at+size]==old and
                new_index[group][rid][1]==len(new),'QuickData identity or new extent')
        out.extend(raw[cursor:header]);out.extend(struct.pack('<III',rid,len(new),0));out.extend(new)
        cursor=at+size;changed[rid]+=1
    if not changed:
        parse_dataset(raw,new_index,key)
        return raw,changed
    out.extend(raw[cursor:]);result=bytes(out)
    new_records=parse_dataset(result,new_index,key)
    require(len(old_records)==len(new_records),'embedded record count changed')
    for a,b in zip(old_records,new_records):
        group,rid,_,at,size=a;ng,nr,_,na,ns=b
        require((group,rid)==(ng,nr),'embedded record identity changed')
        expected=replacements[rid][1] if group=='QuickDatas' and rid in changed else raw[at:at+size]
        require(result[na:na+ns]==expected,'embedded record readback')
    return result,changed
