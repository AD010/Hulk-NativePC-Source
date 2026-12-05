"""Offline native collision material compatibility from exact original header pairs.

Does not prove runtime physics parity. Only unreferenced material surfaces
with the fixed source ECollisionShader body are eligible.
"""
from collections import defaultdict
from pc_breakable_duplicate_texture_routes import possible_routes
from pc_breakable_active_material_routes import PC_COLLISION_CLASS

SOURCE_COLLISION_CLASS = 0x5dba1685
SOURCE_COLLISION_BODY = bytes.fromhex('000000010000000000000000')


def key(surface):
    if (surface['class_id'] != SOURCE_COLLISION_CLASS or
            surface['body'] != SOURCE_COLLISION_BODY or surface['ids'] or surface['tail']):
        return None
    words = surface['w']
    if len(words) < 8:
        raise ValueError('surface header extent')
    return words[:3] + words[4:8]


class CollisionHeaderRoutes:
    def __init__(self):
        self.observations = defaultdict(lambda: defaultdict(list))

    def observe(self, model, source, native, source_role, native_role):
        k = key(source)
        if (k is None or source_role or native_role or
                source['name'].lower() != native['name'].lower() or
                source['w'][:8] != native['w'][:8]):
            return
        # Include incompatible exact-header observations as a veto, rather
        # than silently dropping conflicting material factories or IDs.
        routes = possible_routes(source, native)
        if native['class_id'] != PC_COLLISION_CLASS or native['ids']:
            routes = set()
        self.observations[k][model].append(routes)

    def select(self, source, role):
        k = key(source)
        if k is None or role:
            return set(), set()
        rows = self.observations.get(k, {})
        if len(rows) < 2:
            return set(), set()
        options = set.intersection(*(s for observations in rows.values() for s in observations))
        if len(options) != 1:
            return set(), set()
        route = next(iter(options))
        if route[0] != PC_COLLISION_CLASS or route[1] or route[2] is not None:
            return set(), set()
        return options, set(rows)
