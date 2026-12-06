"""Scoped original white-COLOR layout, with independent legacy codec proof.

The exact common source position/tangent/normal/UV prefix is unchanged.
The 36-byte variant adds a four-byte COLOR0, always white in admitted rows;
the PC LowOpaque declaration contains no COLOR0. Retain all source payloads
in the original bank. This is not a proof of full original shader parity.
"""
from collections import defaultdict
import numpy as np
from pc_breakable_punchout_layout import (
    SOURCE_DECL as PREFIX, NATIVE_DECL, NATIVE_CLASS, LAYOUT, OPS,
    CODEC_CLASSES, authenticate,
)

SOURCE_CLASS = 0x85f216fc
SOURCE_DECL = bytes.fromhex('0200000c10060010100300142e05001c100a002000050100')


def matches(mesh):
    return mesh[1] == SOURCE_DECL and mesh[2] == 36 and not mesh[7]


class WhiteColorLayout:
    def __init__(self, image):
        if not authenticate(image) or SOURCE_DECL[:16] != PREFIX[:16] or SOURCE_DECL[20:] != PREFIX[16:]:
            raise ValueError('original mesh reader or common field layout identity')
        self.codec = defaultdict(lambda: defaultdict(list))
        self.observations = defaultdict(list)
        self.routes = defaultdict(set)

    def observe_codec(self, model, source_class, native_class, source, native, exact_topology, ops):
        if (source_class in CODEC_CLASSES and native_class == NATIVE_CLASS and
                source[1] == PREFIX and source[2] == 32 and not source[7] and
                native[1] == NATIVE_DECL and native[2] == 48 and not native[7] and exact_topology):
            self.codec[source_class][model].append(ops == OPS)

    def observe_model(self, model, source_meshes, native_meshes, source_materials, native_materials,
                      source_raw, native_raw, lanes, route):
        sources = [m for m in source_meshes if source_materials[m[0]]['class_id'] == SOURCE_CLASS and matches(m)]
        if not sources:
            return
        for m in sources:
            a = source_materials[m[0]]
            counterparts = [n for n in native_meshes if native_materials[n[0]]['name'].lower() == a['name'].lower()]
            if not counterparts:
                continue
            good = np.all(lanes(source_raw, m, '>', 'u4', 1, 28) == 0xffffffff)
            good = bool(good and all(native_materials[n[0]]['class_id'] == NATIVE_CLASS and
                                     n[1] == NATIVE_DECL and n[2] == 48 and not n[7] and
                                     np.all(lanes(native_raw, n, '<', 'u4', 4, 32) == 0x3f800000)
                                     for n in counterparts))
            self.observations[model].append(good)
            if good:
                for n in counterparts:
                    v = route(a, native_materials[n[0]])
                    if v is not None:
                        self.routes[v].add(model)

    def select(self, source_class, mesh, native_route, raw, lanes):
        if (source_class != SOURCE_CLASS or not matches(mesh) or native_route[0] != NATIVE_CLASS or
                not np.all(lanes(raw, mesh, '>', 'u4', 1, 28) == 0xffffffff)):
            return None
        if len(self.observations) < 3 or not all(all(v) for v in self.observations.values()):
            return None
        if len(self.routes.get(native_route, ())) < 2:
            return None
        for cls in CODEC_CLASSES:
            rows = self.codec.get(cls, {})
            if len(rows) < 2 or not all(all(v) for v in rows.values()):
                return None
        return LAYOUT
