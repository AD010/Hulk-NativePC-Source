"""Original PunchoutMetal dock layout with ELastGen class 9849a260.

The PC mesh loader is material independent. The original paired dock
materials establish the native declaration; exact prior topology witnesses
establish the common prefix codec. This is a legacy projection only.
"""
from collections import defaultdict
import numpy as np
from pc_breakable_punchout_layout import authenticate, SOURCE_CLASS, SOURCE_DECL, NATIVE_DECL, OPS, LAYOUT, CODEC_CLASSES

NATIVE_CLASS=0x9849a260

class DockLayout:
    def __init__(self,image):
        if not authenticate(image):raise ValueError('original mesh loader identity')
        self.native=defaultdict(list);self.pairs=defaultdict(list)
        self.codec=defaultdict(lambda:defaultdict(list));self.routes=defaultdict(set);self.pair_routes=defaultdict(list)
    @staticmethod
    def native_valid(raw,m,lanes):
        return m[1]==NATIVE_DECL and m[2]==48 and not m[7] and bool(np.all(lanes(raw,m,'<','u4',4,32)==0x3f800000))
    def observe_native(self,model,native,nm,raw,lanes):
        for m in native:
            if nm[m[0]]['class_id']==NATIVE_CLASS:self.native[model].append(self.native_valid(raw,m,lanes))
    def observe_codec(self,model,source_class,native_class,source,native,ops):
        if source_class in CODEC_CLASSES and native_class==0xbb1a407d and source[1]==SOURCE_DECL and source[2]==32 and not source[7] and native[1]==NATIVE_DECL and native[2]==48 and not native[7]:self.codec[source_class][model].append(ops==OPS)
    def observe_pair(self,model,source,native,sm,nm,raw,lanes,route):
        x=[m for m in source if sm[m[0]]['class_id']==SOURCE_CLASS and m[1]==SOURCE_DECL and m[2]==32 and not m[7]]
        n=[m for m in native if nm[m[0]]['class_id']==NATIVE_CLASS]
        if not x or not n:return
        ok=all(self.native_valid(raw,m,lanes) for m in n)
        self.pairs[model].append(ok)
        for a in x:
            for b in n:
                r=route(sm[a[0]],nm[b[0]])
                self.pair_routes[model].append(r if ok else None)
                if r is not None and ok and sm[a[0]]['name'].lower()==nm[b[0]]['name'].lower():self.routes[r].add(model)
    def select(self,source_class,mesh,route):
        if (source_class!=SOURCE_CLASS or mesh[1]!=SOURCE_DECL or mesh[2]!=32 or mesh[7] or route[0]!=NATIVE_CLASS or
            len(self.routes.get(route,()))<2 or len(self.pairs)<4 or sum(map(len,self.native.values()))!=61 or
            not all(all(v) for v in self.native.values()) or not all(all(v) for v in self.pairs.values()) or
            set(self.pair_routes)!=set(self.pairs) or any(r!=route for rr in self.pair_routes.values() for r in rr)):return None
        for c in CODEC_CLASSES:
            r=self.codec[c]
            if len(r)<2 or not all(all(v) for v in r.values()):return None
        return LAYOUT
