"""Offline, reversible model alias and typed source Stage model binding.

Original x86 426C21..426CAE selects independent model (+44) and Havok (+48)
manager keys; the original ERModel loader reads its name separately. Only the
serialized name is rekeyed here. The caller must supply an already validated
native legacy projection of the exact original source model. This is not a
proof of live model lifetime, name-dependent consumers or shader parity.
"""
import hashlib
import struct
import zlib
from collections import Counter
from pc_breakable_dataset_binding import parse_dataset, LIMIT, require

IMAGE_SHA='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
PINS=((0x426c21,0x426caf,'8c16a98e4869aadf1a30c264e7450064a1d8da32bb497fceeb9dd70cb306c863'),
      (0x58d377,0x58d393,'9ac5d4ace952c2e8e2c267ccba3abbc2a72bd44eff99751786637295cf50f0cc'),
      (0x5b3706,0x5b3731,'b9ede86c53579fc0fe4dd45d4d3664e16440318a3d09b78d841bfc2ad4b6b56f'))


def authenticate_model_binding(image):
    sha=lambda b:hashlib.sha256(b).hexdigest()
    return sha(image)==IMAGE_SHA and all(sha(image[a-0x400e00:b-0x400e00])==s for a,b,s in PINS)


def rekey_model(payload,old_key,new_name):
    require(payload[:6]==b'\x01\0\0\0\0\0','native model header')
    end=payload.find(b'\0',6,246)
    require(6<end and end+6<=len(payload),'model name extent')
    name=payload[6:end]
    require(all(32<=b<127 for b in name) and zlib.crc32(name.upper())==old_key,'original model name/key')
    require(isinstance(new_name,bytes) and 0<len(new_name)<=239 and all(32<=b<127 for b in new_name),'new model name')
    key=zlib.crc32(new_name.upper())
    require(key and key!=old_key,'model alias key')
    return key,payload[:6]+new_name+b'\0'+payload[end+1:]


def remap_model_stages(payload,aliases,source_groups,target_groups,schemas,convert,envelope,prefix):
    require((44,b'model',b'&u32',False) in schemas['Stage'],'original Stage model field')
    require(len(set(aliases.values()))==len(aliases) and all(k and a and k!=a for k,a in aliases.items()),'alias map identity')
    orig=convert(payload,'<','>',source_groups,schemas)
    require(orig is not None,'original typed QD')
    _,_,fix,string=envelope(payload,'<');out=bytearray(payload);changes=[]
    for offset,t in sorted(fix.items()):
        if string(t)!=prefix+b'Stage':continue
        pos=72+offset+44
        require(0<=pos<=len(payload)-4,'Stage model extent')
        old=struct.unpack_from('<I',payload,pos)[0]
        if old not in aliases:continue
        new=aliases[old]
        require(new in target_groups['Models'] and new not in source_groups['Models'],'new model owner/key')
        struct.pack_into('<I',out,pos,new);changes.append((pos,old,new))
    expected={(g,aliases.get(k,k) if g=='Models' else k) for g,k in orig[1]}
    result=convert(bytes(out),'<','>',target_groups,schemas)
    require(result is not None and result[1]==expected and result[2]==orig[2],'model dependency graph')
    undo=bytearray(out)
    for pos,old,_ in changes:struct.pack_into('<I',undo,pos,old)
    require(bytes(undo)==payload,'non-model fields changed')
    return bytes(out),changes


def bind_dataset_aliases(raw,key,old_index,new_index,replacements,additions,*,allow_rig_aliases=False):
    """Update exact old embedded QDs, append required model/Havok aliases.

    Skeleton/MOPP/animation aliases are explicitly opt-in for independently
    authenticated rig/animation projections. This is not live rig authority.
    Only existing group envelopes may be extended. additions maps (group,id)
    to exact native bytes supplied by the authenticated caller. Existing
    payloads and their relative order are preserved, including old PC models
    and physics. No inference about missing groups or resource loading.
    """
    old_rows=parse_dataset(raw,old_index,key)
    existing={(g,k) for g,k,*_ in old_rows}
    require(isinstance(allow_rig_aliases,bool),'explicit rig alias policy')
    allowed=('Models','Havoks','Skeletons','HavokMopps','Animations') if allow_rig_aliases else ('Models','Havoks')
    require(all(g in allowed and g in new_index and g in old_index and k in new_index[g] and (g,k) not in existing
                and data and new_index[g][k][1]==len(data) and (k not in old_index[g] or old_index[g][k]==new_index[g][k]) for (g,k),data in additions.items()),'new embedded alias extent/identity')
    # parse_dataset already validates all names, groups and record extents.
    at=13;end=raw.index(b'\0',at)+1;out=bytearray(raw[:end]);at=end
    changes=Counter();inserted=set();expected=[]
    lookup={g.lower():g for g in old_index}
    for _ in range(struct.unpack_from('<I',raw,9)[0]):
        end=raw.index(b'\0',at)+1;group=lookup[raw[at:end-1].decode('ascii').lower()]
        out.extend(raw[at:end]);at=end
        count=struct.unpack_from('<I',raw,at)[0];at+=4
        extra=sorted((k,v) for (g,k),v in additions.items() if g==group)
        out.extend(struct.pack('<I',count+len(extra)))
        for _ in range(count):
            rid,size,reserved=struct.unpack_from('<III',raw,at);at+=12
            data=raw[at:at+size];at+=size
            if group=='QuickDatas' and rid in replacements:
                old,new=replacements[rid]
                require(old!=new and data==old and new and len(new)==new_index[group][rid][1],'embedded QD identity')
                data=new;changes[rid]+=1
            out.extend(struct.pack('<III',rid,len(data),reserved));out.extend(data)
            expected.append((group,rid,data))
        for rid,data in extra:
            out.extend(struct.pack('<III',rid,len(data),0));out.extend(data)
            inserted.add((group,rid));expected.append((group,rid,data))
    require(at==len(raw) and inserted==set(additions) and len(out)<=LIMIT,'alias group/extent')
    require(not additions or changes,'alias insertion without selected QD')
    result=bytes(out);rows=parse_dataset(result,new_index,key)
    require(len(rows)==len(old_rows)+len(additions)==len(expected),'embedded count')
    for (g,k,_,at,size),(eg,ek,data) in zip(rows,expected):
        require((g,k)==(eg,ek) and result[at:at+size]==data,'embedded readback')
    return result,changes,inserted
