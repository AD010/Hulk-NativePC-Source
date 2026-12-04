"""Sequential retail EoR mesh-group reader, PC and Xbox 360.

Only the mesh-group section is decoded. The model footer after this section
is still opaque. Aux words are retained, not assigned runtime semantics.
"""
import math
import struct

import numpy as np


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def read(raw, start, order, material_count):
    need(order in ('<','>') and 0<=start<=len(raw)-8, 'mesh groups header extent')
    scale,count=struct.unpack_from(order+'fI',raw,start)
    need(scale==1.0 and count<=10000, 'mesh groups header')
    at=start+8;groups=[]
    for group_index in range(count):
        begin=at
        need(at+37<=len(raw), 'mesh group extent')
        group_id,*bounds=struct.unpack_from(order+'i6f',raw,at)
        reserved,=struct.unpack_from(order+'I',raw,at+28)
        aux_count=raw[at+32];at+=33
        need(not reserved and at+4*aux_count+4<=len(raw) and
             all(map(math.isfinite,bounds)) and all(a<=b for a,b in zip(bounds[:3],bounds[3:])),
             'mesh group bounds/aux extent')
        aux=list(struct.unpack_from(order+str(aux_count)+'I',raw,at));at+=4*aux_count
        mesh_count,=struct.unpack_from(order+'I',raw,at);at+=4
        need(mesh_count<=10000, 'mesh group count')
        meshes=[]
        for mesh_index in range(mesh_count):
            # Preserve the HSM3GEO1 source offset convention (one byte
            # before the material ordinal, including the final count byte
            # for the first mesh). Counts themselves are full-width u32.
            source_offset=at-1
            need(at+7<=len(raw), 'mesh header extent')
            material,=struct.unpack_from(order+'I',raw,at)
            attrs,stride,zero=raw[at+4:at+7];at+=7
            need(material<material_count and 2<=attrs<=16 and 12<=stride<=192 and
                 stride%4==0 and zero==0, 'mesh header/material index')
            decl_size=4*attrs-(order=='<')
            need(at+decl_size+(8 if order=='<' else 7)<=len(raw), 'mesh declaration/count extent')
            decl=raw[at:at+decl_size];at+=decl_size
            need(decl[:4]==b'\x02\x00\x00\x0c', 'mesh position declaration')
            if order=='<':
                ni,nv=struct.unpack_from('<II',raw,at);at+=8
            else:
                ni=int.from_bytes(raw[at:at+3],'big');nv,=struct.unpack_from('>I',raw,at+3);at+=7
            ib=at;vb=ib+2*ni;finish=vb+nv*stride
            need(3<=ni<=65535 and ni%3==0 and 3<=nv<=65535 and finish+6<=len(raw), 'mesh payload extent')
            indices=np.frombuffer(raw,dtype=order+'u2',count=ni,offset=ib)
            need(int(indices.max())==nv-1, 'mesh index bounds')
            positions=np.ndarray((nv,3),dtype=order+'f4',buffer=raw,offset=vb,strides=(stride,4))
            need(np.isfinite(positions).all() and np.abs(positions).max()<=1e6, 'mesh positions')
            palette_count,=struct.unpack_from(order+'H',raw,finish)
            at=finish+2+2*palette_count
            need(palette_count<=31 and at+4<=len(raw), 'mesh palette extent')
            palette=list(struct.unpack_from(order+str(palette_count)+'H',raw,finish+2))
            need(len(set(palette))==palette_count and all(v<=121 for v in palette), 'mesh palette identity')
            need(raw[at:at+4]==bytes(4), 'mesh suffix');at+=4
            meshes.append({'source_offset':source_offset,'material_index':material,'mesh_index':mesh_index,
                           'declaration':decl.hex(),'attributes':attrs,'source_stride':stride,
                           'vertices':nv,'indices':ni,'index_offset':ib,'vertex_offset':vb,
                           'vertex_end':finish,'end':at,'bone_palette':palette})
        groups.append({'group_index':group_index,'source_offset':begin,'group_id':group_id,
                       'bounds':bounds,'aux_words':aux,'end':at,'meshes':meshes})
    need(at+48<=len(raw), 'model footer extent')
    return at,groups


EXPECTED_BAD={(0x9fa72a41,2076):(4,18,0,0),(0xa97c9d10,28844):(16,0,0,0),
              (0xde7bad86,25998):(16,0,0,0)}


def invalid_half(raw,mesh):
    decl=bytes.fromhex(mesh['declaration']);counts=[]
    for t,u,j,end in struct.iter_unpack('4B',decl):
        if t!=0x2e:continue
        need(8<=end<=mesh['source_stride'],'HALF attribute extent')
        shape=(mesh['vertices'],4);stride=(mesh['source_stride'],2)
        offset=mesh['vertex_offset']+end-8
        v=np.ndarray(shape,dtype='>f2',buffer=raw,offset=offset,strides=stride)
        mask=~np.isfinite(v)
        if mask.any():
            bits=np.ndarray(shape,dtype='>u2',buffer=raw,offset=offset,strides=stride)
            need(np.isinf(v[mask]).all() and set(map(int,bits[mask]))<={0x7c00,0xfc00},'unsupported HALF nonfinite type')
            counts.append((u,j,tuple(map(int,mask.sum(axis=0)))))
    need(len(counts)==1 and counts[0][:2]==(5,0),'unsupported nonfinite lane')
    return counts[0][2]
