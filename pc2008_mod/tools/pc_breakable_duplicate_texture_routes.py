"""Constrained exact source-to-PC texture routes for repeated source IDs.

Offline legacy material candidate only. Never infer Xbox shader equivalence.
"""
from collections import defaultdict
from itertools import product
import math
import struct
from pc_breakable_active_material_routes import family, PC_COLLISION_CLASS


def possible_routes(source, native):
    ids = source['ids']
    extra = struct.unpack_from('<I', native['tail'])[0]
    axes = [tuple(i for i, v in enumerate(ids) if v == t) for t in native['ids']]
    axes.append(tuple(i for i, v in enumerate(ids) if v == extra) if extra else (None,))
    # Bound enumeration; an ambiguous or unsupported witness is not a proof.
    if not all(axes) or math.prod(map(len, axes)) > 4096:
        return set()
    return {(native['class_id'], tuple(p[:-1]), p[-1], native['tail'][4:])
            for p in product(*axes)}


class DuplicateTextureRoutes:
    def __init__(self):
        self.observations = defaultdict(lambda: defaultdict(list))

    @staticmethod
    def key(source, role):
        return family(source), role, source['name'].lower()

    def observe(self, model, source, native, source_role, native_role):
        if (not source_role or not native_role or
                source['name'].lower() != native['name'].lower() or
                source['w'][:3] + source['w'][4:8] != native['w'][:3] + native['w'][4:8]):
            return
        # Do not ignore a conflicting paired witness merely because its IDs
        # cannot be expressed as a source slot mapping. An empty set vetoes.
        self.observations[self.key(source, source_role)][model].append(possible_routes(source, native))

    def select(self, source, role):
        if not role or len(set(source['ids'])) == len(source['ids']):
            return set(), set()
        rows = self.observations.get(self.key(source, role), {})
        if len(rows) < 2:
            return set(), set()
        options = set.intersection(*(s for observations in rows.values() for s in observations))
        if not options:
            return set(), set()
        ids = source['ids']
        payloads = {(c, tuple(ids[j] for j in slots), 0 if extra is None else ids[extra], tail)
                    for c, slots, extra, tail in options}
        if len(payloads) != 1 or next(iter(payloads))[0] == PC_COLLISION_CLASS:
            return set(), set()
        # Slot ambiguity is allowed only when all assignments emit identical
        # native bytes for this particular target. Deterministic representative.
        return {min(options, key=repr)}, set(rows)
