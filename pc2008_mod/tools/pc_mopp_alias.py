"""Reversible PC MOPP resource name and packfile key alias, no VM edits."""
import struct,zlib
MAGIC=bytes.fromhex('57e0e05710c0c010')

def rekey(payload,old_key,new_name):
    if not isinstance(payload,bytes) or not isinstance(new_name,bytes):raise ValueError('byte inputs required')
    mark=payload.find(MAGIC,0,256)
    if not 5<mark<=244:raise ValueError('MOPP envelope')
    name=payload[:mark-4]
    if not name.endswith(b'\0') or b'\0' in name[:-1] or zlib.crc32(name[:-1].upper())!=old_key:raise ValueError('old MOPP identity')
    pack=bytearray(payload[mark:])
    if len(pack)<64 or struct.unpack_from('<I',payload,mark-4)[0]!=len(pack) or struct.unpack_from('<II',pack,8)!=(old_key,5) or pack[16:20]!=b'\x04\x01\x00\x01' or pack[40:64]!=b'Havok-5.1.0-r1\0'+b'\xff'*9:raise ValueError('MOPP native header')
    if not 0<len(new_name)<=128 or any(not 32<=x<127 for x in new_name):raise ValueError('new MOPP name')
    key=zlib.crc32(new_name.upper())
    if not key or key==old_key:raise ValueError('new MOPP key')
    struct.pack_into('<I',pack,8,key)
    return key,new_name+b'\0'+struct.pack('<I',len(pack))+bytes(pack)
