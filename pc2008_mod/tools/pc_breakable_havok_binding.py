"""Reversible original Havok resource alias and typed Stage+48 remapping.
Offline candidates only; does not infer live model ownership.
"""
import struct
import zlib
MAGIC=bytes.fromhex('57e0e05710c0c010')

def need(ok,msg):
    if not ok:raise ValueError(msg)

def rekey(payload,old_key,new_name):
    mark=payload.find(MAGIC,0,256)
    need(mark>11 and payload[:6]==bytes(6) and payload[mark-1]==1,'Havok envelope')
    name=payload[6:mark-5]
    need(name.endswith(b'\0') and zlib.crc32(name[:-1].upper())==old_key,'old Havok identity')
    need(isinstance(new_name,bytes) and 0<len(new_name)<=128 and all(32<=v<127 for v in new_name),'new Havok name')
    key=zlib.crc32(new_name.upper())
    need(key and key!=old_key,'new Havok key')
    pack=bytearray(payload[mark:])
    need(len(pack)>=64 and len(pack)==struct.unpack_from('<I',payload,mark-5)[0] and
         struct.unpack_from('<II',pack,8)==(old_key,5) and pack[16:20]==b'\x04\x01\x00\x01','native Havok header')
    struct.pack_into('<I',pack,8,key)
    return key,bytes(6)+new_name+b'\0'+struct.pack('<I',len(pack))+b'\1'+pack

def remap_source_stages(payload,aliases,source_groups,target_groups,schemas,convert,envelope,prefix):
    """Use the authenticated typed original QD codec before and after."""
    orig=convert(payload,'<','>',source_groups,schemas)
    need(orig is not None and (48,b'havok',b'&u32',False) in schemas['Stage'],'original Stage havok field')
    _,_,fix,string=envelope(payload,'<');out=bytearray(payload);changes=[]
    for at,t in sorted(fix.items()):
        if string(t)!=prefix+b'Stage':continue
        pos=72+at+48;old=struct.unpack_from('<I',payload,pos)[0]
        if old not in aliases:continue
        new=aliases[old]
        need(old and new and new!=old and new in target_groups['Havoks'],'missing alias')
        struct.pack_into('<I',out,pos,new);changes.append((pos,old,new))
    expected={(g,aliases.get(k,k) if g=='Havoks' else k) for g,k in orig[1]}
    result=convert(bytes(out),'<','>',target_groups,schemas)
    need(result is not None and result[1]==expected and result[2]==orig[2],'changed dependency graph')
    undo=bytearray(out)
    for pos,old,_ in changes:struct.pack_into('<I',undo,pos,old)
    need(bytes(undo)==payload,'nonreference bytes changed')
    return bytes(out),changes
