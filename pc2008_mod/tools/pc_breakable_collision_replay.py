"""Resolve ONLY the two previously authenticated inactive collision UV bodies.
Visible materials keep exact source material keys and semantic counted slots.
All matching retail observations are vetoes, including unsupported routes.
This is a staged legacy resource projection, not native Xbox shader parity.
"""
from pc_breakable_collision_inactive_uv import ROUTES,TAIL_A,authenticate_pc_image
from pc_breakable_collision_header_routes import SOURCE_COLLISION_BODY,SOURCE_COLLISION_CLASS


def select_replay(surface,role,staged,owners,retail):
    if len(owners)<2 or not staged or None in staged:
        return None
    collision=(not role and surface['class_id']==SOURCE_COLLISION_CLASS and
               surface['body']==SOURCE_COLLISION_BODY and not surface['ids'] and not surface['tail'])
    if collision and staged<=ROUTES and retail and retail<=ROUTES:
        # Do not fabricate a body. If both inactive variants occurred, choose A.
        return next(iter(staged)) if len(staged)==1 else (0xeeda7df3,(),None,TAIL_A)
    if len(staged)!=1 or (retail and retail!=staged):
        return None
    return next(iter(staged))
