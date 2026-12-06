"""Exact legacy LowOpaque diffuse parameter route, not high-end shader parity.

The original PC class ELastGenRigidShader is registered with LowOpaque.
Its counted texture loader writes at descriptor first-texture-slot + index.
The original group-1 descriptor identifies that first slot as DiffuseMap.
An independently authenticated source WIR2 record identifies the original
DiffuseMap slot by its parameter CRC, not texture filename or pixel similarity.
No new material class, numeric value, or source texture ID is invented.
"""
import hashlib
import struct
import zlib

PC_IMAGE_SHA = '6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
FACTORY_SHA = '18f67085b21d57e8ee87aaaf612603fa7d3b6c739349e16f48283b03146e5292'
LOADER_SHA = 'e7b93e257f3eb294bbd305e8e3109e2d6f8c4c9340e1435775c578bd94ffc6eb'
LOW_OPAQUE_SHA = 'bb0f6b3a6a576c1cd42a91dadd19f3018f992a9951917d9de3585440e867f084'
DESCRIPTOR_SHA = '3b1698aa185f50b1e3c225e8d0053fd02be2a74c0e2bd5b62aca930f6a653dd4'
WIR2_SHA = 'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5'
DIFFUSE = 0xc73d1ca5
RIGID = 0xbb1a407d


def sha(b):
    return hashlib.sha256(b).hexdigest()


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def authenticate_pc(image, effect):
    require(sha(image)==PC_IMAGE_SHA and sha(effect)==LOW_OPAQUE_SHA, 'original image/effect')
    require(sha(image[0x596d4b-0x400e00:0x596d62-0x400e00])==FACTORY_SHA and
            sha(image[0x5d77fb-0x400e00:0x5d78dd-0x400e00])==LOADER_SHA, 'original factory/loader')
    require(effect.startswith(b'LowOpaque\0') and zlib.crc32(b'DiffuseMap')==DIFFUSE and
            zlib.crc32(b'ELastGenRigidShader')==RIGID, 'original parameter/class names')
    # 3827 is a byte offset in the independently pinned original effect.
    d=effect[3827:3827+84]
    require(sha(d)==DESCRIPTOR_SHA and struct.unpack_from('<IHH',d)==(1,7,4048), 'group 1 descriptor')
    first=struct.unpack_from('<H',d,22)[0]
    names=struct.unpack_from('<7I',d,28)
    encoded=struct.unpack_from('<7I',d,56)
    require(first==251 and names.count(DIFFUSE)==1 and
            encoded[names.index(DIFFUSE)]==0x2a04fb and d[12]==2, 'first counted texture is DiffuseMap')
    return True


def source_diffuse_ordinals(wire):
    require(sha(wire)==WIR2_SHA and wire[:8]==b'HSM3WIR2' and struct.unpack_from('<II',wire,8)==(2,11622), 'authored catalog')
    at=16; result={}; count=0
    while at<len(wire):
        require(at+40<=len(wire), 'record extent')
        model,ordinal,cls,effect,key,slots,h0,h1,n,nt=struct.unpack_from('<10I',wire,at);at+=40
        require(model and cls and effect and ordinal<1024 and nt<=n<=slots<=512 and at+36*n<=len(wire), 'record header')
        fields=[struct.unpack_from('<9I',wire,at+36*j) for j in range(n)];at+=36*n
        tex=[f for f in fields if f[1]==1]
        require(len(tex)==nt and all(f[2]==1 and f[4]>>16==0x2a and f[5] for f in tex), 'texture fields')
        ordinal_tuple=tuple(i for i,f in enumerate(tex) if f[3]==DIFFUSE)
        require(len(ordinal_tuple)<=1, 'duplicate diffuse parameter')
        if cls in result: require(result[cls]==ordinal_tuple, 'class descriptor drift')
        result[cls]=ordinal_tuple;count+=1
    require(at==len(wire) and count==11622 and len(result)==77, 'catalog census')
    return result


def select_diffuse_route(source,native,schemas):
    # Never use this route for a second counted texture or a non-null extra
    # texture. The original descriptor contains a second LightMap field;
    # that field requires its own evidence and is deliberately excluded.
    if native['class_id']!=RIGID or len(native['ids'])!=1 or len(native['tail'])!=53:
        return None
    if struct.unpack_from('<I',native['tail'])[0]!=0:
        return None
    candidates=schemas.get(source['class_id'],())
    if len(candidates)!=1 or candidates[0]>=len(source['ids']) or not source['ids'][candidates[0]]:
        return None
    # When an original PC texture already occurs in the source, reject a
    # contradictory semantic assignment instead of overriding evidence.
    pc_id=native['ids'][0]
    if pc_id in source['ids'] and pc_id!=source['ids'][candidates[0]]:
        return None
    return RIGID,candidates,None,native['tail'][4:]
