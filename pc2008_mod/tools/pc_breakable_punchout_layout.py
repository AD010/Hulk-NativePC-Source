"""Scoped legacy PunchoutMetal declaration compatibility, not shader parity.

Original mesh loader consumes the serialized declaration and stride, not
material class. Exact same-declaration topology witnesses establish the
lane codec; original PunchoutMetal/LastGenRigid model witnesses establish
which native declaration to use. No material selection is performed here.
"""
from collections import defaultdict
import hashlib
import numpy as np

SOURCE_CLASS=0x09c92d4f
NATIVE_CLASS=0xbb1a407d
SOURCE_DECL=bytes.fromhex('0200000c10060010100300142e05001c00050100')
NATIVE_DECL=bytes.fromhex('0200000c0403001003050020030501')
OPS=(('position',0,0,12),('reverse',12,16,4),('half',16,20,16),('ones',32,0,16))
LAYOUT=(NATIVE_DECL,48,OPS)
# Exact original retail factory and material-independent mesh/declaration loaders.
EXE_SHA='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
PINS=((0x5d9f87,0x5da0bc,'8a897ebf9cee0ce08387ff39645734d796a36041800eb3d8f868f75bd2f546bd'),
      (0x5da992,0x5daa3a,'57263cfebea3a7b2281179d3ec4b2bc3eaa1621333d09bc2c71df13a2728666e'),
      (0x596d4b,0x596d62,'18f67085b21d57e8ee87aaaf612603fa7d3b6c739349e16f48283b03146e5292'))
CODEC_CLASSES=frozenset((0x4d82b383,0x2d7fc44c))


def authenticate(image):
    return hashlib.sha256(image).hexdigest()==EXE_SHA and all(
        hashlib.sha256(image[a-0x400e00:b-0x400e00]).hexdigest()==h for a,b,h in PINS)


class PunchoutLayout:
    def __init__(self,image):
        if not authenticate(image):raise ValueError('original mesh loader identity')
        self.model_observations=defaultdict(list)
        self.route_witnesses=defaultdict(set)
        self.codec_observations=defaultdict(lambda:defaultdict(list))

    def observe_codec(self,model,source_class,native_class,source,native,exact_topology,ops):
        if (source_class not in CODEC_CLASSES or native_class!=NATIVE_CLASS or
                source[1]!=SOURCE_DECL or source[2]!=32 or source[7] or
                native[1]!=NATIVE_DECL or native[2]!=48 or native[7] or not exact_topology):return
        self.codec_observations[source_class][model].append(ops==OPS)

    def observe_model(self,model,source_meshes,native_meshes,source_materials,native_materials,raw,lanes,route):
        source=[m for m in source_meshes if source_materials[m[0]]['class_id']==SOURCE_CLASS and m[1]==SOURCE_DECL and m[2]==32 and not m[7]]
        native=[m for m in native_meshes if native_materials[m[0]]['class_id']==NATIVE_CLASS]
        if not source or not native:return
        # All native meshes of the target class in every relevant original
        # model must use exactly this declaration and the authored UV1 ones.
        good=all(m[1]==NATIVE_DECL and m[2]==48 and not m[7] and
                 np.all(lanes(raw,m,'<','u4',4,32)==0x3f800000) for m in native)
        self.model_observations[model].append(bool(good))
        if not good:return
        for m in source:
            a=source_materials[m[0]]
            for n in native:
                b=native_materials[n[0]]
                if a['name'].lower()!=b['name'].lower():continue
                v=route(a,b)
                if v is not None:self.route_witnesses[v].add(model)

    def select(self,source_class,source_mesh,native_route):
        if (source_class!=SOURCE_CLASS or source_mesh[1]!=SOURCE_DECL or
            source_mesh[2]!=32 or source_mesh[7] or native_route[0]!=NATIVE_CLASS):return None,set()
        rows=self.model_observations; matches=self.route_witnesses.get(native_route,set())
        if len(rows)<3 or not all(all(v) for v in rows.values()) or len(matches)<2:return None,set()
        for cls in CODEC_CLASSES:
            v=self.codec_observations.get(cls,{})
            if len(v)<2 or not all(all(x) for x in v.values()):return None,set()
        return LAYOUT,set(rows)
