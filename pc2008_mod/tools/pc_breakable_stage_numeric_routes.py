"""Combine separately authenticated material reader and observed scalar pairs.

This is a named legacy LowOpaque projection. All target source header words
and original WIR2 values remain unchanged. A scalar pair must have been
seen in the original PC/USA material family; no extrapolation.
"""
from collections import defaultdict
from pc_breakable_collision_split_header import authenticate_split_reader
from pc_breakable_observed_numeric_routes import authenticate_numeric, CLASSES, NATIVE_CLASS
from pc_breakable_diffuse_parameter_routes import require


def key(a, role):
    if a['class_id'] not in CLASSES or len(a['tail']) != 20 or not role:
        return None
    return (a['class_id'],a['body'][:8],len(a['ids']),a['tail'][:12],role,a['name'].lower())


class NamedIndependentNumericRoutes:
    def __init__(self,image,effect,wire):
        require(authenticate_split_reader(image),'original separate reader')
        self.rows=authenticate_numeric(image,effect,wire)
        self.observations=defaultdict(list)

    def verify(self,model,ordinal,a):
        if a['class_id'] in CLASSES:
            require(self.rows.get((model,ordinal))==(a['class_id'],a['w'][9],a['tail']),'original scalar identity')

    def observe(self,model,ordinal,a,b,ar,br,route):
        k=key(a,ar)
        if k is None or a['name'].lower()!=b['name'].lower():return
        self.verify(model,ordinal,a)
        self.observations[k].append((model,route if br and route is not None and route[0]==NATIVE_CLASS else None,a['tail'][12:]))

    def select(self,model,ordinal,a,role):
        self.verify(model,ordinal,a)
        k=key(a,role)
        if k is None:return None
        rows=self.observations.get(k,())
        routes={r for _,r,_ in rows}; witnesses={m for m,_,_ in rows}; values={v for _,_,v in rows}
        if len(routes)!=1 or None in routes or len(witnesses)<3 or len(values)<2 or a['tail'][12:] not in values:
            return None
        return (52,),next(iter(routes)),witnesses
