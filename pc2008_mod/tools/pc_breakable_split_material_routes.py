"""Original material factory receives only stream, not separate model headers.

Scope: paired original same-name surfaces, matching rendered/unrendered role,
source body/family and seven source header words. All original observations
participate, including failed routes. Physical flags of the target model are
always retained; this is a legacy material candidate, not physics parity.
"""
from collections import defaultdict
from pc_breakable_collision_split_header import authenticate_split_reader


def keys(source, role):
    w=source['w']; h=w[:3]+w[4:8]
    exact=(source['class_id'],source['body'])
    family=(source['class_id'],source['body'][:8],len(source['ids']),source['tail'])
    return [(20,exact,h,role),(21,family,h,role,source['name'].lower()),(22,family,h,role)]


class SplitMaterialRoutes:
    def __init__(self, image):
        if not authenticate_split_reader(image):
            raise ValueError('original independent header/material reader identity')
        self.options=defaultdict(set)
        self.conflicts=defaultdict(set)
        self.witnesses=defaultdict(set)

    def observe(self, model, source, native, source_role, native_role, route):
        if source['name'].lower()!=native['name'].lower() or bool(source_role)!=bool(native_role):
            return
        diff={i for i in range(8) if source['w'][i]!=native['w'][i]}
        for key in keys(source,source_role):
            if diff-{3,6,7} or route is None:
                self.conflicts[key].add(model)
            else:
                self.options[key].add(route)
                self.witnesses[key].add(model)

    def select(self, source, role):
        for key in keys(source,role):
            options=self.options.get(key,set());witnesses=self.witnesses.get(key,set())
            if len(options)==1 and not self.conflicts.get(key,set()) and len(witnesses)>=2:
                return key[0],set(options),set(witnesses)
        return None,set(),set()
