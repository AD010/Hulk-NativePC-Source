"""Private Xbox environment cube import into the original PC TXFL/D3D9 format.

Face order and BC3 block bytes were independently verified against all six
faces of the shared original irridiance_sunset_e cube. The nine Xbox-only
cubes are additional indexed resources, not automatically bound materials.
"""
import hashlib
import json
import struct
import tempfile
import zlib
from pathlib import Path

TEMPLATE_KEY=0x252b5a1c
TEMPLATE_SHA='00e61fd1dc926863373af3dba21a59b176cebd2302c294f1a2e1cb7ee2d484c4'
# Original USA texture identity, name, dimensions and source record SHA256.
SOURCE={
    TEMPLATE_KEY:('irridiance_sunset_e',64,'a1e632db023bce5039742d26b069249f4175e6677086a0ec121b66f51c98ad1e'),
    0x35fcd195:('e_cityskyline_test_r',32,'c27c7b6e62ce703ae35bf415fcf9ee6188cb4121612cd0d88ca4c7126a9fcc83'),
    0x3e7b6bee:('bf_room2_r',128,'a735c7338930aa5523a80e47e6d4e136cd9932e4e9f2e5678d7fb05e03450c3a'),
    0x53c91211:('appalachia_01_r',128,'5985fcd21753fbd5355f07ef9458d5b76ce00f446a4fec88098124ba9028960d'),
    0x640ef50f:('e_enclave_r',128,'15742f9922c3c47a677396dafa9f1dc12276af178d2f2872bf856d987094c53c'),
    0x8fab3e8f:('e_city01_r',256,'36342a45fac8a375041261d51cb5d8bb3cd24f6f339394e3baf25e0bff477178'),
    0xd348e1b3:('system_envmap_r',256,'e0be2dfedf3b3040c9dedbe93507cf47f5ff8bcee88ebe58965159a4eb3eda92'),
    0xd6fa06b9:('e_frontend_city_r',128,'4726c53ed55629d9e90a1d043e5daaa3a7f9a5061f10df85df918a197bebfdbf'),
    0xde7c26f4:('e_clouds_r',128,'e84a957b8f62d2eef925cc65627c459f7acb851a9a547108fe202acf64bacc0a'),
    0xe0d30a5c:('irridiancetest_cloudy_e',64,'fb60f12b2f4b06fe8faa36479180149d5dfd93c98c1ae2c5d8c89ef8bf970a94'),
}
# Pin exact generated PC records, not just a user-provided DDS header.
OUTPUT={
    0x35fcd195:'bcbdabb16df2281be06eb915fbc488fe03576499836121bc370b1cc208fe37ac',
    0x3e7b6bee:'58527d3554e746a03adbd0fc0b3702a9c2497a7d39e614f7772e1b467e5faa3a',
    0x53c91211:'6f9a4634cf6c6190fa355c2a3e212c8e3736a9836a18ffefbcda0d3f4dcae3ce',
    0x640ef50f:'54b76013f617568e2900b42814c186288794ef7d9a28dcb98c82623f6692df27',
    0x8fab3e8f:'e1c0cb429c29d19097e8fdacaacbfa1a93c0869d187c4c1934f0c18c041ee0b3',
    0xd348e1b3:'395c64fb1e5d4fcc3cbaf59485099274a64d4496645cb5c68f00b2f9131db1c7',
    0xd6fa06b9:'bc175564b8abfcd899cbbf45e98629e8b0e632d8f1c13f084e0d203e425f0691',
    0xde7c26f4:'f3ee7f4907459af515f280923dd452d68490cc006fbbdc35d9b6c1d163c5eaa6',
    0xe0d30a5c:'282a279deaa8f3aec90fe33b8cb6e2d6071528b77024401cca4b433da2c967b3',
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def tiled_offset(x,y,pitch):
    # Same BC3 tile equation as the original native EoR texture decoder.
    v=(((((y>>5)*(pitch>>5)+(x>>5))<<6)|(((y>>1)&7)<<3)|(x&7))<<4)
    pipe=((x>>3)&3)^(((y>>3)&1)<<1)
    return ((y&1)<<4)|(pipe<<6)|(((y>>4)&1)<<11)|(v&15)|(((v>>4)&1)<<5)|(((v>>5)&7)<<8)|((v>>8)<<12)


def decode_faces(raw,key):
    require(key in SOURCE,'unknown original cube identity')
    name,width,digest=SOURCE[key]
    name=name.encode('ascii')
    require(sha(raw)==digest and raw.startswith(b'LFXT'+name+b'\0') and
            zlib.crc32(name.upper())==key,'original cube identity differs')
    base=5+len(name)
    desc=struct.unpack('>13I',raw[-52:])
    require(desc[:7]==(3,1,0,0,0,0xffff0000,0xffff0000) and
            desc[8]==20 and desc[10:]==(0xd10,0,0xe00) and
            desc[9]>>26==5 and (desc[9]&8191)+1==width and
            ((desc[9]>>13)&8191)+1==width and
            desc[7]&3==2 and desc[7]>>31,'invalid BC3 cube descriptor')
    blocks=width//4;pitch=(blocks+31)&~31;face_size=pitch*pitch*16
    u32=lambda at:struct.unpack_from('>I',raw,at)[0]
    require(((desc[7]>>22)&511)*32==pitch*4 and
            u32(base+1)&65535==width and u32(base+5)&65535==width and
            u32(base+13)==1 and u32(base+17)==6*face_size and raw[base+21]==0,
            'invalid standalone cube allocation')
    at=base+22
    require(u32(at)==len(raw)-at-4 and u32(at+4)==len(raw)-at-8 and
            len(raw)-at-8-52==6*face_size,'invalid cube section length')
    source=memoryview(raw)[at+8:-52]
    faces=[]
    for i in range(6):
        face=source[i*face_size:(i+1)*face_size]
        pixels=bytearray(blocks*blocks*16)
        for y in range(blocks):
            for x in range(blocks):
                src=tiled_offset(x,y,pitch)
                dst=(y*blocks+x)*16
                require(src+16<=face_size,'cube tile outside face')
                pixels[dst:dst+16]=face[src:src+16]
        faces.append(bytes(pixels))
    return name,width,faces


def encode_pc(template,name,width,faces):
    require(sha(template)==TEMPLATE_SHA,'wrong PC cube template')
    require(width in (32,64,128,256) and len(faces)==6 and
            all(len(face)==width*width for face in faces),'invalid BC3 cube face extent')
    base=template.index(b'\0',4)+1
    header=bytearray(template[base:base+26+128])
    require(len(header)==154 and header[26:30]==b'DDS ' and
            struct.unpack_from('<B2If2IBI',header)==(0,64,64,64.,1,4096,0,24704),
            'PC cube envelope drift')
    # The original PC cube has no mip chain: face_bytes is one face;
    # the final envelope length includes the DDS header and all six faces.
    struct.pack_into('<B2If2IBI',header,0,0,width,width,float(width),1,width*width,0,128+6*width*width)
    struct.pack_into('<II',header,26+12,width,width)
    return b'TXFL'+name+b'\0'+header+b''.join(faces)


def convert(template,raw,key):
    name,width,faces=decode_faces(raw,key)
    result=encode_pc(template,name,width,faces)
    if key==TEMPLATE_KEY:
        require(result==template,'original PC/Xbox face-order reference differs')
    else:
        require(sha(result)==OUTPUT.get(key),'unexpected converted PC cube identity')
    return result


def validate_extra_cube(payload,key,template):
    """Builder gate: only the exact source-proven Xbox-only cube bytes."""
    require(key in OUTPUT and sha(payload)==OUTPUT[key],'unapproved extra PC cube')
    name,width,_=SOURCE[key]
    prefix=b'TXFL'+name.encode('ascii')+b'\0'
    require(payload.startswith(prefix) and len(payload)==len(prefix)+154+6*width*width,
            'invalid extra PC cube length/name')
    at=len(prefix)+154
    faces=[payload[at+i*width*width:at+(i+1)*width*width] for i in range(6)]
    require(payload==encode_pc(template,name.encode('ascii'),width,faces),'extra PC cube envelope differs')


def stage(pc_index,pc_arc,xb_index,xb_arc,region,out):
    import build_hulk_pc_bridge as world
    import xbox_texture_to_dds as codec
    require(region=='usa','cube importer requires verified USA source')
    raw=pc_index.read_bytes()
    require(sha(raw)==world.SHA256_PC_INDEX,'wrong original PC index')
    pc=dict(world.parse_index(raw))['Textures']
    xb=codec.read_index(xb_index,region)['Textures']
    require(not out.exists(),'output exists')
    out.parent.mkdir(parents=True,exist_ok=True)
    with codec.ArchiveReader(pc_arc,pc) as p, codec.ArchiveReader(xb_arc,xb) as x, \
         tempfile.TemporaryDirectory(prefix='.pc-cubes-',dir=out.parent) as temp:
        template=p.read(TEMPLATE_KEY)
        convert(template,x.read(TEMPLATE_KEY),TEMPLATE_KEY)
        rows=[];root=Path(temp)/'complete';root.mkdir()
        for key in sorted(OUTPUT):
            require(key not in pc,'extra cube already exists in original PC')
            payload=convert(template,x.read(key),key)
            validate_extra_cube(payload,key,template)
            name=f'{key:08x}.txfl'
            (root/name).write_bytes(payload)
            rows.append({'resource_hash':key,'pc_payload_path':name,'sha256':sha(payload),
                         'dependencies':[]})
        require(bool(rows),'no extra cube records')
        (root/'world.json').write_text(json.dumps({'format':'HulkBridgePC-world-v1',
            'platform':'PC_D3D9','groups':{'Textures':rows},'candidate_only':True,
            'live_game_verified':False},indent=2)+'\n',encoding='utf-8')
        require(not out.exists(),'output exists')
        root.rename(out)
    return out/'world.json'
