"""Complete existing exact QuickData dependency sets in PC dataset groups.
Offline only: no group invention, no replacing existing resource payloads,
no additions unreferenced by an exact QuickData already in the level.
"""
import struct
from pc_breakable_dataset_binding import parse_dataset, require, LIMIT


def complete_dependencies(raw,key,index,expected,required,resources):
    """expected: QD ID -> exact bytes; required: QD ID -> dependency keys.
    resources: authenticated global (group,ID) -> exact serialized bytes.
    Returns (new envelope, inserted set, matched QD IDs).
    """
    require(set(expected)==set(required),'QD dependency map')
    before=parse_dataset(raw,index,key)
    existing={(g,i):raw[p:p+n] for g,i,_,p,n in before}
    matched={i for (g,i) in existing if g=='QuickDatas' and i in expected}
    deps=set()
    for i in matched:
        require(existing['QuickDatas',i]==expected[i],'embedded QD source mismatch')
        deps.update(required[i])
    require(all(g in ('Models','Havoks') and i in index[g] and (g,i) in resources and
                resources[g,i] and len(resources[g,i])==index[g][i][1] for g,i in deps),'dependency identity or extent')
    require(all(existing[k]==resources[k] for k in deps&existing.keys()),'existing dependency payload mismatch')
    additions={k:resources[k] for k in deps-existing.keys()}
    if not additions:return raw,set(),matched
    # parse_dataset verified all names, group identities and record extents.
    at=raw.index(b'\0',13)+1;out=bytearray(raw[:at]);inserted=set();order=[]
    lookup={g.lower():g for g in index}
    for _ in range(struct.unpack_from('<I',raw,9)[0]):
        end=raw.index(b'\0',at)+1;group=lookup[raw[at:end-1].decode('ascii').lower()]
        out.extend(raw[at:end]);at=end
        count=struct.unpack_from('<I',raw,at)[0];at+=4
        extra=sorted((i,v) for (g,i),v in additions.items() if g==group)
        out.extend(struct.pack('<I',count+len(extra)))
        for _ in range(count):
            i,n,_=struct.unpack_from('<III',raw,at);end=at+12+n
            out.extend(raw[at:end]);at=end;order.append((group,i))
        for i,v in extra:
            out.extend(struct.pack('<III',i,len(v),0));out.extend(v)
            inserted.add((group,i));order.append((group,i))
    require(at==len(raw) and inserted==set(additions) and len(out)<=LIMIT,'missing group or output extent')
    result=bytes(out);after=parse_dataset(result,index,key)
    require([(g,i) for g,i,*_ in after]==order,'embedded ordering changed')
    require(len(after)==len(before)+len(additions),'embedded count changed')
    for g,i,_,p,n in after:
        k=(g,i);require(result[p:p+n]==(existing[k] if k in existing else additions[k]),'embedded readback mismatch')
    return result,inserted,matched
