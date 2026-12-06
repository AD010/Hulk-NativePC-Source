"""Original EStorable event graph reader, limited to authenticated classes.
No event execution, resource activation or pose equivalence is inferred.
"""
from pc_animation_codec_extended import need, UnsupportedEventGraph, authenticate as authenticate_base, sha
import struct, zlib
# Case-sensitive original EStorable registry keys, versions and readers.
CLASSES={0xf76b628f:(0,None),0x059bdd64:(0,None),
         0x69eaaab1:(1,'script'),0xdaff33de:(0,'particle'),0xbc85ff41:(0,'symbol'),0x5f330d35:(0,'bool')}

def graph(n,read,words,string):
    need(0<n<=4096,'event object count')
    types=[];seen=set()
    while len(types)<n:
        cid,version,count=read('IHI')
        if cid not in CLASSES:raise UnsupportedEventGraph(f'unknown event class {cid:08x}')
        v,body=CLASSES[cid]
        need(cid not in seen and version==v and count<=n-len(types),'event class group')
        seen.add(cid)
        need(body is not None or count==0,'unsupported base object')
        types.extend([body]*count)
    references=[]
    for body in types:
        if body=='script':
            read('I');string(1024)
            count,=read('I');need(count<=4096,'script reference count')
            for _ in range(count):
                ref,=read('I');need(ref<=n,'script reference extent');references.append(ref)
            count,=read('I');words(count)
        elif body=='particle':read('4I')
        elif body=='symbol':read('I');string(1024)
        elif body=='bool':read('B')
        else:raise UnsupportedEventGraph('unimplemented event body')
        marker,=read('B');need(marker==0xb7,'event object terminator')
    root,=read('I');need(root<n,'event graph root extent')
    return len(types),len(references)

# Exact original x86 reader, registration and construction windows.
CODE=(
    (0x604cc0,0x604e35,'7c2a092b0e03acfdb2a546e5d7b5e38693feb14c415a1a4662b17c058cbd70e3'),
    (0x605550,0x605576,'662b20664330f3935cabfcbedb07492e8f8b44a98d926ef24e6ad2df67b697d4'),
    (0x6055a0,0x605605,'83db4aefa161e1efb9391638d6784414ddeef57fd0b6cc53eca4b08c3857483b'),
    (0x5ff000,0x5ff035,'05be6e99e1c79adf9320cec6af8574191fd5583fad89a2a6582a95a5db0f7d62'),
    (0x7c1c20,0x7c1c4b,'57281d00a02f4a6248631517e69ce52ce9d8c5ebd36afd4724438b5366749ebc'),
    (0x7c1d40,0x7c1d6b,'4c5d24182d4475efbd36596ed596d1412ff028b220baa0ed3e7455778239bbda'),
    (0x7c1e40,0x7c1e6b,'b216d253c71fcceb68262fc9ba7936d6a29e1ce35fffc020f40cf565df4f1c1c'),
    (0x7c2380,0x7c23ab,'a0b9107d0567a4655bdd00217afec5da1b0171bc5f280167a2ac2509911d1307'),
    (0x7c23b0,0x7c23db,'ec27a4e3e536efbef676027edb7f5196307d0fe503c2225927b57cb50b2125b1'),
    (0x7c1cb0,0x7c1cdb,'98a3fd79c20191c8e6ea32ec676890db6f476ca299c0801f319d0d7718cb2c83'),
    (0x619710,0x61972a,'686349c422e23abccf5b8ad58ee75456856edcc5c47bddb0bf47b4620c4b2b8e'),
    (0x61a1d0,0x61a20b,'e2622ffc051d69b92eb7ef8a8f5a401770aff3dcac7a18cfe8dfe851ebf42392'),
    (0x607130,0x607174,'ff3af90bfeb567974b75aafa1d404412892f516281a6827fdc1b156f3e822029'),
    (0x5fe980,0x5fe9b3,'9ef0610f145e0d808d2fb934127c6e40aa4a3c21ce12cd88dcd3f50878b7e7f0'),
    (0x4731a0,0x4731e9,'0ca5507f6826d651f370bdb80d060dcd38571d1db0294f41d339796833d883fa'),
    (0x61a0f0,0x61a134,'20a7daca17382e275ddf9a7577762bde126e5da05fdf416e670a0f0c660fcdb1'),
    (0x606fb0,0x606fd5,'9dccff65c65eda4a1d85c1c88ae04ac6ea7c16537fb7ca8aae6c263b98040aa4'),
    (0x5fe860,0x5fe884,'a35e85d666d46184f3f73c0f785d813f55d0e902f28294af4514520c8c9ac78e'),
    (0x6047e0,0x60482f,'354bddd13cb867cba0a5af8398d61d066c97ab6e34349b43de245cdfeba6344f'),
    (0x611a90,0x611aea,'5886de99487a7e4a0069a6503ac25f89be4d3c4c7d0e12b3cf8cb47a74c54062'),
    (0x5de286,0x5de2cc,'d119d4ac3998261873b1e3541046870b3b00b933793cdbe126e5d8209e274ddd'),
)
REGISTRATIONS=(
    (0xf76b628f,0,b'EStorable',0x80537c,0x7c1d40,0x600210,0,0),
    (0x059bdd64,0,b'EAttribute',0x8050f8,0x7c1c20,0x5fd940,0,0),
    (0x69eaaab1,1,b'EScriptHandlerCall',0x806038,0x7c23b0,0x61a1d0,0x805f28,0x61a0f0),
    (0xdaff33de,0,b'EParticleAimEventParam',0x805f10,0x7c2380,0x619710,0x80421c,0x4731a0),
    (0xbc85ff41,0,b'EASymbol',0x8054a8,0x7c1e40,0x607130,0x7d022c,0x606fb0),
    (0x5f330d35,0,b'EABool',0x805170,0x7c1cb0,0x5fe980,0x7cf194,0x5fe860),
)
def authenticate(exe):
    if not authenticate_base(exe):return False
    def at(va,n):return exe[va-0x400e00:va-0x400e00+n]
    if not all(sha(at(a,b-a))==h for a,b,h in CODE):return False
    for cid,version,name,nameva,registration,ctor,vt,reader in REGISTRATIONS:
        if zlib.crc32(name)!=cid or at(nameva,len(name)+1)!=name+b'\0':return False
        if at(registration+5,5)!=b'\x68'+struct.pack('<I',nameva) or at(registration+10,2)!=bytes((0x6a,version)):return False
        if at(registration+22,5)!=b'\x68'+struct.pack('<I',ctor):return False
        # Static factory registration call must actually target EStorable class constructor.
        call=at(registration+32,5)
        if call[:1]!=b'\xe8' or registration+37+struct.unpack('<i',call[1:])[0]!=0x6055a0:return False
        if vt and (at(vt+28,4)!=struct.pack('<I',reader) or struct.pack('<I',vt) not in at(ctor,60)):return False
    return True
