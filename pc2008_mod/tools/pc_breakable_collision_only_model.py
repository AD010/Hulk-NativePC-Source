"""Exact collision-only whole-model compatibility, derived from original pairs.

This is an offline legacy material route. No shader/physics execution claim.
"""
from collections import defaultdict
from pc_breakable_collision_family_routes import family, authenticate_source
from pc_breakable_collision_split_header import authenticate_split_reader
from pc_breakable_collision_header_routes import PC_COLLISION_CLASS
from pc_breakable_collision_inactive_uv import ROUTES, TAIL_A

def model_shape(kind, surfaces, groups):
    return (kind == 0 and len(surfaces) == 1 and family(surfaces[0]) is not None
            and len(groups) == 1 and not groups[0][3])

class CollisionOnlyModelRoutes:
    def __init__(self, pc_image, source_image):
        if not authenticate_split_reader(pc_image) or not authenticate_source(source_image):
            raise ValueError("original factory identity")
        self.rows = defaultdict(list)
    def observe(self, model, source_kind, source_surfaces, source_groups,
                native_kind, native_surfaces, native_groups, route, source_stats, native_stats):
        if not model_shape(source_kind,source_surfaces,source_groups):
            return
        # A source-only no-mesh model whose original PC counterpart renders
        # is an incompatible observation, not positive evidence.
        if native_kind != 0 or len(native_surfaces)!=1 or len(native_groups)!=1 or native_groups[0][3]:
            self.rows[model].append((None,False,{},{}))
            return
        a,b=source_surfaces[0],native_surfaces[0]
        diff={i for i in range(8) if a['w'][i]!=b['w'][i]}
        self.rows[model].append((route(a,b),diff <= {3,6,7},dict(source_stats),dict(native_stats)))
    def select(self, kind, surfaces, groups, stats):
        if not model_shape(kind,surfaces,groups):
            return set(),set()
        # Restrict to a single serialized collision block with one polygon.
        # A source/native original pair must independently witness that
        # structure. Vertex count may differ for triangles vs quads.
        if stats.get('blocks')!=1 or stats.get('primitives')!=1 or stats.get('branches')!=0 or stats.get('leaves')!=1 or stats.get('offsets')!=0 or stats.get('ranges')!=1 or stats.get('vertices') not in (3,4) or stats.get('vectors')!=0:
            return set(),set()
        allrows=[v for rr in self.rows.values() for v in rr]
        if len(self.rows)<3 or any(len(rr)!=1 for rr in self.rows.values()) or any(rt not in ROUTES or not ok for rt,ok,_,_ in allrows):
            return set(),set()
        if len({rt for rt,_,_,_ in allrows})!=len(ROUTES):
            return set(),set()
        witnesses={k for k,rr in self.rows.items() for _,_,x,y in rr
                   if all(x.get(f)==stats.get(f)==y.get(f) for f in ('blocks','primitives','branches','leaves','offsets','ranges','vectors'))
                   and x.get('vertices') in (3,4) and y.get('vertices') in (3,4)}
        if not witnesses:
            return set(),set()
        return {(PC_COLLISION_CLASS,(),None,TAIL_A)},set(self.rows)
