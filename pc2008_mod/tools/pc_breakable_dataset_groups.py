"""Authenticated expansion of absent structural groups in retail ERDataset.
The original reader 5dc602 reads the group count and 5dc3f6 loops over
named groups, resolves the manager by name and reads their record counts.
Only original observed group names and original index ordering are used.
This is offline serialization, not live manager/rig authority.
"""
import hashlib,struct
from pc_breakable_dataset_binding import parse_dataset,require,LIMIT

IMAGE_SHA='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
PINS=((0x59a6e5,0x59a718,'b8af8a37d3c295c95a18d0b7705cde08a857d40787d24ef2a5fad08bf6f69532'),(0x5dc602,0x5dc7c0,'52be606f886106c81878fadf61fca3bd252d57c5d054032779d421d67fcd2fc8'),(0x5dc3f6,0x5dc534,'d7b3a1296ee9c2b1ee187b5ef17e0f195752b5a9f148186ca438d7e1e8ab684b'),(0x5c7dba,0x5c7ef4,'89af2dfbc037f47eb16d8f3b02885efd564ea6530f0325b9e9a4060e3a5c3b48'))
STRUCTURAL=frozenset(('Skeletons','HavokMopps','Animations'))

def authenticate_dataset_groups(image):
    sha=lambda b:hashlib.sha256(b).hexdigest()
    return sha(image)==IMAGE_SHA and all(sha(image[a-0x400e00:b-0x400e00])==h for a,b,h in PINS)

def _groups(raw,index,key):
    parse_dataset(raw,index,key)
    start=raw.index(b'\0',13)+1;at=start;lookup={g.lower():g for g in index};groups={}
    for _ in range(struct.unpack_from('<I',raw,9)[0]):
        begin=at;end=raw.index(b'\0',at);label=raw[at:end];g=lookup[label.decode('ascii').lower()];at=end+1
        n=struct.unpack_from('<I',raw,at)[0];at+=4
        for _ in range(n):at+=12+struct.unpack_from('<I',raw,at+4)[0]
        groups[g]=(label,raw[begin:at],n)
    require(at==len(raw),'group envelope extent')
    order={g:i for i,g in enumerate(reversed(index))}
    require(list(groups)==sorted(groups,key=order.__getitem__),'original group ordering')
    return start,groups

def expand_dataset_groups(raw,key,index,missing,witnesses,image):
    """Add empty original group envelopes, to be populated atomically by caller.
    witnesses: (original level ID, exact native level bytes) pairs. Caller
    authenticates archive identity and the actual dependencies before use.
    No unknown groups, ordering changes, invented names or existing edits.
    """
    require(authenticate_dataset_groups(image),'original ERDataset reader')
    start,groups=_groups(raw,index,key);missing=set(missing)
    require(missing<=STRUCTURAL and not missing&groups.keys() and missing<=index.keys(),'new structural groups only')
    if not missing:return raw
    labels={g:set() for g in missing};owners={g:set() for g in missing}
    for k,b in witnesses:
        require(k!=key,'independent group witness')
        _,w=_groups(b,index,k)
        for g in missing&w.keys():
            label,_,count=w[g]
            if count:labels[g].add(label);owners[g].add(k)
    require(all(len(labels[g])==1 and len(owners[g])>=2 for g in missing),'two original group witnesses')
    out=bytearray(raw[:start]);struct.pack_into('<I',out,9,len(groups)+len(missing))
    for g in reversed(index):
        if g in groups:out.extend(groups[g][1])
        elif g in missing:out.extend(next(iter(labels[g]))+b'\0'+bytes(4))
    require(len(out)<=LIMIT,'group expansion extent');result=bytes(out);_,after=_groups(result,index,key)
    require(set(after)==set(groups)|missing and all(after[g]==v for g,v in groups.items()) and all(after[g][2]==0 for g in missing),'group expansion preservation')
    require(parse_dataset(result,index,key)==parse_dataset(raw,index,key) or [(g,i,raw[p:p+n]) for g,i,_,p,n in parse_dataset(raw,index,key)]==[(g,i,result[p:p+n]) for g,i,_,p,n in parse_dataset(result,index,key)],'record preservation')
    return result
