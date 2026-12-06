"""Bounded unrendered slot match in two-surface, single-mesh models."""
from pc_breakable_collision_header_routes import key, PC_COLLISION_CLASS
from pc_breakable_collision_inactive_uv import TAIL_A
from pc_breakable_collision_family_routes import authenticate_source
from pc_breakable_collision_split_header import authenticate_split_reader

SOURCE_KEY=(0,0,0xffffffff,0,1,327703,0)
NATIVE_KEY=(0,0,0xffffffff,0,1,327959,0)
EXPECTED=(PC_COLLISION_CLASS,(),None,TAIL_A)

def shape(kind, surfaces, groups):
    return (kind==0 and len(surfaces)==2 and len(groups)==1
            and groups[0][0]==1 and not groups[0][2]
            and len(groups[0][3])==1 and groups[0][3][0][0]==0
            and not groups[0][3][0][7])

def stats_match(a,b):
    fields=('blocks','primitive_bytes','primitives','offsets','branches','leaves','vertices','ranges','vectors')
    return all(f in a and f in b and a[f]==b[f] for f in fields)

class CollisionSingleMeshRoutes:
    def __init__(self,pc_image,source_image):
        if not authenticate_split_reader(pc_image) or not authenticate_source(source_image):
            raise ValueError('original identity')
        self.rows={}
    def observe(self,model,xk,xs,xg,pk,ps,pg,route,xstat,pstat):
        # Every original model with this source key is considered, even
        # if its native shape or material is incompatible.
        matches=[i for i,a in enumerate(xs) if key(a)==SOURCE_KEY]
        if not matches:return
        ok=(matches==[1] and shape(xk,xs,xg) and shape(pk,ps,pg)
            and xs[1]['name'].lower()==b'blinn1'
            and xs[0]['class_id']==0x4d82b383
            and ps[0]['class_id']==0x61d217b2
            and ps[1]['name'].lower()==b'blinn3'
            and ps[1]['w'][:3]+ps[1]['w'][4:8]==NATIVE_KEY
            and route(xs[1],ps[1])==EXPECTED
            and xstat.get('blocks')==pstat.get('blocks')==1
            and xstat.get('vertices')==pstat.get('vertices')==24
            and xstat.get('vectors')==pstat.get('vectors')==0)
        self.rows.setdefault(model,[]).append((ok,dict(xstat)))
    def select(self,kind,surfaces,groups,stats):
        if not shape(kind,surfaces,groups) or key(surfaces[1])!=SOURCE_KEY or surfaces[1]['name'].lower()!=b'blinn1' or surfaces[0]['class_id']!=0x4d82b383:
            return set(),set()
        if len(self.rows)<2 or any(len(rr)!=1 or not rr[0][0] for rr in self.rows.values()):
            return set(),set()
        # Exact source-side collision topology census, not equality of
        # original native/source collision payloads or runtime behavior.
        if not any(stats_match(stats,rr[0][1]) for rr in self.rows.values()):
            return set(),set()
        return {EXPECTED},set(self.rows)
