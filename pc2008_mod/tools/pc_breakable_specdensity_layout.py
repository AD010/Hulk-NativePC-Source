"""Original PlasticSpecDensity to LowOpaque declaration projection.

Material-independent PC mesh loader and two independent exact topology
codec classes establish the prefix conversion. Three original same-name
material/mesh pairs establish the PC layout and constant UV1 for this route.
No assertion of high-end source shader equivalence.
"""
from collections import defaultdict
import numpy as np
from pc_breakable_punchout_layout import authenticate,SOURCE_DECL,NATIVE_DECL,OPS,LAYOUT,CODEC_CLASSES

SOURCE_CLASS=0x106e9398
NATIVE_CLASS=0xbb1a407d
ORIGINAL_PAIRS=frozenset((0x443d3566,0x9ba5577f,0xa0868dc2))

class SpecDensityLayout:
    def __init__(self,image):
        if not authenticate(image):raise ValueError('original mesh loader identity')
        self.pairs=defaultdict(list);self.codec=defaultdict(lambda:defaultdict(list))
    def observe_codec(self,model,source_class,native_class,source,native,ops):
        if (source_class in CODEC_CLASSES and native_class==NATIVE_CLASS and
            source[1]==SOURCE_DECL and source[2]==32 and not source[7] and
            native[1]==NATIVE_DECL and native[2]==48 and not native[7]):
            self.codec[source_class][model].append(ops==OPS)
    def observe_pair(self,model,source,native,sm,nm,raw,lanes,route):
        for a in source:
            x=sm[a[0]]
            if x['class_id']!=SOURCE_CLASS:continue
            for b in native:
                n=nm[b[0]]
                if x['name'].lower()!=n['name'].lower():continue
                ok=(a[1]==SOURCE_DECL and a[2]==32 and not a[7] and
                    n['class_id']==NATIVE_CLASS and b[1]==NATIVE_DECL and b[2]==48 and not b[7] and
                    bool(np.all(lanes(raw,b,'<','u4',4,32)==0x3f800000)))
                self.pairs[model].append(route(x,n) if ok else None)
    def select(self,source_class,mesh,route):
        if (source_class!=SOURCE_CLASS or mesh[1]!=SOURCE_DECL or mesh[2]!=32 or mesh[7] or
            route[0]!=NATIVE_CLASS or set(self.pairs)!=ORIGINAL_PAIRS or
            any(r!=route for rows in self.pairs.values() for r in rows)):
            return None
        for c in CODEC_CLASSES:
            r=self.codec[c]
            if len(r)<2 or not all(all(v) for v in r.values()):return None
        return LAYOUT
