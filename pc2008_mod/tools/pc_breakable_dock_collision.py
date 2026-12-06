"""Scoped collision-only material projection for the original dock chain.

Both target source stages are authenticated. The reference is an ORIGINAL
same-ID PC/USA collision-only model, not a converted model. Physical surface
words, geometry and collision payload come exclusively from the target.
The native collision class body is an observed original body; no claim of
runtime equivalence of physical flags, nor a general collision fallback.
"""
from pc_breakable_collision_split_header import authenticate_split_reader
from pc_breakable_collision_header_routes import key,PC_COLLISION_CLASS
from pc_breakable_collision_inactive_uv import ROUTES,TAIL_B
from pc_breakable_diffuse_parameter_routes import sha,require

TARGET=0x4634517c
SIBLING=0x7dc2402b
WITNESS=0x04635eb6
QD=0x0c91ae0a
EXPECTED=(PC_COLLISION_CLASS,(),None,TAIL_B)
PINS=(
'b01e1fbdd517d0452556e771a85ab3d3ebc351084ccc572e971cac8219933eef',
'52c985b8c7a9ec118d12e46de54d917af3d8e6e3c8677379f5aa5ccb2144f402',
'94add0de09b0d6165a66a3c52bcfbf097cc9891146f7a0bd6493cfdc4cdf7c24',
'24477c5ba8b105613b70c5500bc4746a34cd333b5ded79d54364a5e841fb964b',
'5df7ccb0a98cc160844a5f5bde6b7a3047c0bf0fe0f43586c5da1508fc718b96')

def scoped_route(target,sibling,source,native,stages):
    # Model tuple: name, kind, surfaces, parsed groups. Validate the original
    # collision-only witness contains no rendered mesh and exactly one surface.
    tn,tk,ts,tg=target;sn,sk,ss,sg=sibling;xn,xk,xs,xg=source;pn,pk,ps,pg=native
    if (tn!=b'perimeter_docks_woodpiling' or sn!=tn+b'_destroyed' or
        xn!=pn or xn!=b'p_mis_storefrontspawner_collision' or
        any(k!=0 for k in (tk,sk,xk,pk)) or len(ts)!=2 or len(ss)!=2 or len(xs)!=1 or len(ps)!=1 or
        tuple(stages)!=(TARGET,SIBLING,0)):return None
    used=lambda groups:{m[0] for g in groups for m in g[3]}
    if used(tg)!={0} or used(sg)!={0} or used(xg) or used(pg):return None
    a,b=ts; c,d=ss; x=xs[0];p=ps[0]
    # Same visible authored material in both original stages, and same
    # exact serialized collision body. The scalar and physical flags are
    # separately read; keep them verbatim, never replace from the witness.
    if (a['body']!=c['body'] or a['class_id']!=c['class_id'] or a['name']!=c['name'] or
        a['w'][:3]+a['w'][4:8]!=c['w'][:3]+c['w'][4:8] or
        b['name']!=d['name'] or b['body']!=d['body'] or
        key(b)!=(0,0,0xffffffff,0,1,393495,0) or key(x)!=key(b) or
        key(d)!=(0,0,0xffffffff,0,1,327959,0)):return None
    if (p['ids'] or p['tail'][:4]!=bytes(4) or
        any(x['w'][i]!=p['w'][i] for i in (0,1,2,4,5,7))):return None
    route=(p['class_id'],(),None,p['tail'][4:])
    return route if route==EXPECTED and route in ROUTES else None

class DockCollisionRoute:
    def __init__(self,image,raws,models,stages):
        require(authenticate_split_reader(image) and tuple(sha(r) for r in raws)==PINS,'original dock/witness identity')
        self.route=scoped_route(*models,stages)
        require(self.route is not None,'original scoped dock collision evidence')
    def select(self,model,ordinal,role):
        if model==TARGET and ordinal==1 and not role:return (64,),self.route,{WITNESS,SIBLING}
        return None
