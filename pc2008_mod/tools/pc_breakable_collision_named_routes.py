"""Exact-name refinement of conflicting unreferenced collision materials.

The original eight-word pair admission is unchanged. Distinguish a source
surface name only when all original same-name pairs agree. No runtime
physics equivalence or rendered geometry admission is inferred.
"""
from collections import defaultdict
from pc_breakable_collision_header_routes import key, PC_COLLISION_CLASS
from pc_breakable_duplicate_texture_routes import possible_routes


class CollisionNamedRoutes:
    def __init__(self):
        self.observations = defaultdict(lambda: defaultdict(list))

    @staticmethod
    def identity(source):
        k = key(source)
        return None if k is None else (k, source['name'].lower())

    def observe(self, model, source, native, source_role, native_role):
        k = self.identity(source)
        if (k is None or source_role or native_role or
                source['name'].lower() != native['name'].lower() or
                source['w'][:8] != native['w'][:8]):
            return
        options = possible_routes(source, native)
        if native['class_id'] != PC_COLLISION_CLASS or native['ids']:
            options = set()
        self.observations[k][model].append(options)

    def select(self, source, role):
        k = self.identity(source)
        if k is None or role:
            return set(), set()
        rows = self.observations.get(k, {})
        if len(rows) < 3:
            return set(), set()
        options = set.intersection(*(s for observations in rows.values() for s in observations))
        if len(options) != 1:
            return set(), set()
        c, slots, extra, _ = next(iter(options))
        if c != PC_COLLISION_CLASS or slots or extra is not None:
            return set(), set()
        return options, set(rows)
