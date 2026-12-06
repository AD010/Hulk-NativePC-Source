"""Exact original PC/USA stage-local material route for two-surface models.

Both original QDs must have the same indexed key, stage count, and a common
model anchor at the same ordinal. The relevant stage must match the original
control fields (except carryableType, which is unrelated to material loading).
Require one active surface with the same serialized DiffuseMap ID and one
unreferenced collision surface, independently authenticated loader and schema.
This is a legacy PC projection, not original high-end shader parity.
"""
from collections import defaultdict
import struct
from pc_breakable_diffuse_parameter_routes import sha,require
from pc_breakable_counted_texture_routes import select_counted_route
from pc_breakable_collision_split_header import authenticate_split_reader
from pc_breakable_collision_inactive_uv import ROUTES
from pc_breakable_collision_header_routes import key as collision_key

PC_QD_SHA='03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa'
USA_QD_SHA='0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb'
DIFFUSE=0xc73d1ca5
NATIVE_CLASS=0xbb1a407d
SOURCE_CLASS=0x4d82b383


def pair_stages(source,native):
    if len(source)!=len(native) or not source or not all(len(s)==23 for s in (*source,*native)):
        return []
    # A common, nonzero original model anchor establishes the same ordered
    # destruction sequence. No matching by model name or guessed offsets.
    if not any(x[11] and x[11]==y[11] for x,y in zip(source,native)):
        return []
    return [(j,x[11],y[11]) for j,(x,y) in enumerate(zip(source,native))
            if x[11] and y[11] and x[11]!=y[11] and x[2:11]==y[2:11] and
            x[11]==x[12] and y[11]==y[12] and x[13]==y[13]]


def material_pair(xs,ps,xroles,proles,source_names,native_names):
    if len(xs)!=2 or len(ps)!=2 or set(xroles)!={0,1} or set(proles)!={0,1}:
        return None
    xr=[i for i,r in xroles.items() if r];pr=[i for i,r in proles.items() if r]
    if len(xr)!=1 or len(pr)!=1:return None
    i,j=xr[0],pr[0];a,b=xs[i],ps[j];c,d=xs[1-i],ps[1-j]
    if a['class_id']!=SOURCE_CLASS or b['class_id']!=NATIVE_CLASS or collision_key(c) is None:
        return None
    # Exact known rigid layout, not a guessed declaration conversion.
    source_decl=bytes.fromhex('0200000c10060010100300142e05001c00050100')
    native_decl=bytes.fromhex('0200000c0403001003050020030501')
    if xroles[i]!=((source_decl,32,False),) or proles[j]!=((native_decl,48,False),):return None
    if any(a['w'][n]!=b['w'][n] for n in (0,1,2,4,5,6,7)) or any(c['w'][n]!=d['w'][n] for n in (0,1,2,4,5)):
        return None
    r=select_counted_route(a,b,source_names,native_names)
    if r is None or len(r[1])!=1 or r[2] is not None or native_names[b['class_id']][:1]!=(DIFFUSE,) or len(b['ids'])!=1 or b['ids'][0]!=a['ids'][r[1][0]]:
        return None
    coll=(d['class_id'],(),None,d['tail'][4:])
    if d['ids'] or d['tail'][:4]!=bytes(4) or coll not in ROUTES:return None
    out=[None,None];out[i]=r;out[1-i]=coll
    return tuple(out)


class CrossPlatformStageRoutes:
    def __init__(self,image,source_qd,pc_qd):
        require(authenticate_split_reader(image) and sha(source_qd)==USA_QD_SHA and sha(pc_qd)==PC_QD_SHA,'original stage archives')
        self.rows=defaultdict(list)
    def observe(self,q,ordinal,source,native,options):
        self.rows[source].append((q,ordinal,native,options))
    def select(self,model,ordinal):
        rows=self.rows.get(model,())
        if not rows or any(r[3] is None for r in rows):return None
        options={r[3] for r in rows}
        if len(options)!=1:return None
        opt=next(iter(options))
        if not 0<=ordinal<len(opt):return None
        return (58,),opt[ordinal],{r[2] for r in rows}
