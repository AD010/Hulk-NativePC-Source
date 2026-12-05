"""Strict two-stage trashcan legacy material witness.

The native material body is the original PC projection, not equivalence
of the USA shader. Source WIR2 fields must remain untouched. Callers must
use authenticated original archive bytes and typed QD roundtrips.
"""
from collections import defaultdict
import hashlib
import struct
from pc_breakable_duplicate_texture_routes import possible_routes
from pc_breakable_punchout_layout import SOURCE_CLASS, NATIVE_CLASS, SOURCE_DECL, NATIVE_DECL

SOURCE_ROLE=((SOURCE_DECL,32,False),)
NATIVE_ROLE=((NATIVE_DECL,48,False),)
SOURCE_HEADER=(0,0,0xffffffff,0,1,0,0)
BEFORE=struct.pack('>5f',1,1,1,25,1)
AFTER=struct.pack('>5f',1,1,1,1,0)
SOURCE_PREFIX=struct.pack('>II',3,8)
SOURCE_END_IDS=(2224953880,1339321748)
ORIGINAL_PC_QD_SHA='ebeb7eb88af08eec81da5d5ada43cc634aa1ae7e963d60f7038478baacf3bc70'
ORIGINAL_QD=0x3d22ee26
ORIGINAL_PAIR=(0xefff6870,0xe3a29de8)


def stage_pair(raw,endian,envelope,prefix):
    """Extract only the two exact typed Stage objects; preserve full signature."""
    try:
        h,d,fix,string=envelope(raw,endian)
        u=lambda at:struct.unpack_from(endian+'I',d,at)[0]
        if string(fix.get(0,0))!=prefix+b'Data':return None
        p=u(56)
        if p<64 or p%4 or p+184>h[6] or u(p-4)!=2:return None
        if any(string(fix.get(p+j*92,0))!=prefix+b'Stage' for j in range(2)):return None
        ids=tuple(u(p+j*92+44) for j in range(2))
        if not all(ids) or ids[0]==ids[1] or any(u(p+j*92+48)!=ids[j] for j in range(2)):return None
        sig=(tuple(u(j) for j in range(4,56,4)),tuple(tuple(u(p+i*92+j) for j in range(4,44,4)) for i in range(2)))
        return ids,sig
    except (ValueError,KeyError,IndexError,struct.error):return None


def header(m):return m['w'][:3]+m['w'][4:8]


def family(a,b,ar,br):
    return (ar==br==SOURCE_ROLE and a['class_id']==b['class_id']==SOURCE_CLASS and
            header(a)==header(b)==SOURCE_HEADER and a['body'][:8]==b['body'][:8]==SOURCE_PREFIX and
            a['tail']==BEFORE and b['tail']==AFTER and a['ids']==b['ids'] and
            len(a['ids'])==5 and len(set(a['ids']))==5 and a['ids'][-2:]==SOURCE_END_IDS)


def names_match(a,b):return a['name'].lower()==b['name'].lower()


def native_route(a,b,role):
    if (role!=NATIVE_ROLE or b['class_id']!=NATIVE_CLASS or not names_match(a,b) or
            header(a)!=header(b) or len(b['ids'])!=1 or b['ids'][0]!=a['ids'][0] or
            len(b['tail'])!=53 or b['tail'][:4]!=bytes(4)):return set()
    return possible_routes(a,b)


def same_trashcan_pair(names):
    before,after=names
    return before.startswith(b'p_city_trashcan_') and before.endswith(b'_unbroken') and after==before[:-len(b'_unbroken')]+b'_destroyed'


class TrashcanStageRoutes:
    def __init__(self,source_pair,native_pair,native_qd,source_names,source_materials,native_materials,source_roles,native_roles):
        # One exact original intact/destroyed pair, not an invented universal rule.
        if (not source_pair or not native_pair or source_pair[0]!=ORIGINAL_PAIR or native_pair[0]!=ORIGINAL_PAIR or
                hashlib.sha256(native_qd).hexdigest()!=ORIGINAL_PC_QD_SHA or not same_trashcan_pair(source_names)):
            raise ValueError('original PC/USA stage identity')
        a,b=source_materials;pa,pb=native_materials;ar,br=source_roles;pr,qr=native_roles
        if not family(a,b,ar,br):raise ValueError('original source transition')
        x,y=native_route(a,pa,pr),native_route(b,pb,qr)
        if len(x)!=1 or x!=y or pa['body']!=pb['body']:raise ValueError('original native transition')
        self.signature=source_pair[1];self.route=next(iter(x))

    def select(self,pair,names,source_materials,source_roles,native_before,native_before_role):
        if (not pair or pair[0]==ORIGINAL_PAIR or pair[1]!=self.signature or not same_trashcan_pair(names)):
            return set(),set()
        a,b=source_materials;ar,br=source_roles
        if not family(a,b,ar,br) or native_route(a,native_before,native_before_role)!={self.route}:
            return set(),set()
        return {self.route},set(ORIGINAL_PAIR)
