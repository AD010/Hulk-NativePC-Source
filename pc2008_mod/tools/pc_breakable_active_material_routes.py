"""Exact source material family with an independently witnessed rendered role.

This selects a legacy PC-compatible material candidate, not a native SM3
shader-equivalence proof. Mesh roles and layout conversion are separate gates.
"""
from collections import defaultdict

PC_COLLISION_CLASS = 0xeeda7df3


def mesh_roles(groups):
    """Set of source declarations, strides and palette-presence per surface."""
    roles = defaultdict(set)
    for group in groups:
        for mesh in group[3]:
            roles[mesh[0]].add((mesh[1], mesh[2], bool(mesh[7])))
    return {i: tuple(sorted(rows)) for i, rows in roles.items()}


def family(material):
    words = material['w']
    return (material['class_id'], words[:3] + words[4:8],
            material['body'][:8], len(material['ids']), material['tail'])


class ActiveMaterialRoutes:
    def __init__(self):
        self.routes = defaultdict(set)
        self.models = defaultdict(set)

    def observe(self, model, source, native, source_role, native_role, route):
        # Original PC surface deserializer reads word 3 into +1c separately
        # before passing only the stream to the material factory. Preserve
        # that word from the target source, never from a witness.
        if (not source_role or not native_role or route is None or
                source['name'].lower() != native['name'].lower() or
                source['w'][:3] + source['w'][4:8] !=
                native['w'][:3] + native['w'][4:8]):
            return
        key = (family(source), source_role)
        self.routes[key].add(route)
        self.models[key].add(model)

    def select(self, source, role):
        if not role:
            return set(), set()
        key = (family(source), role)
        options = self.routes.get(key, set())
        models = self.models.get(key, set())
        # Multiple independent original model IDs and no conflicting route.
        # A collision class cannot supply rendered geometry.
        if (len(options) != 1 or len(models) < 2 or
                next(iter(options))[0] == PC_COLLISION_CLASS):
            return set(), set()
        return set(options), set(models)
