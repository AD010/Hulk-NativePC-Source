"""Legacy-only material projection, from original paired PC/USA resources.
The complete source material stays in WIR2; this does not establish shader parity.
"""
from collections import defaultdict
from pc_breakable_counted_texture_routes import select_counted_route


def header(a):
    w=a['w'];return w[:3]+w[4:6]+w[7:8]


def key(a,role):
    return a['class_id'],header(a),a['body'][:8],len(a['ids']),role


class SpecularReplay:
    def __init__(self,projection,source,native,allowed):
        self.projection=projection
        self.source=source;self.native=native;self.allowed=allowed
        self.routes=defaultdict(set);self.owners=defaultdict(set);self.tails=defaultdict(set)

    def observe(self,model,ordinal,a,b,ar,br):
        if not ar or not br or a['name'].lower()!=b['name'].lower() or header(a)!=header(b):return
        if not self.projection.verify(model,ordinal,a):return
        k=key(a,ar);v=select_counted_route(a,b,self.source,self.native)
        if not self.allowed(a,ar,v,self.source,self.native):v=None
        self.routes[k].add(v);self.owners[k].add(model);self.tails[k].add(a['tail'])

    def select(self,model,ordinal,a,role):
        if not role or not self.projection.verify(model,ordinal,a):return None
        k=key(a,role);routes=self.routes.get(k,set());owners=self.owners.get(k,set())
        if len(routes)!=1 or None in routes or len(owners)<3 or len(self.tails[k])<2:return None
        v=next(iter(routes))
        if not self.allowed(a,role,v,self.source,self.native):return None
        return v,sorted(owners)
