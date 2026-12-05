"""Scoped original ECollisionShader -> native collision body compatibility.

Only the exact unrendered USA body and observed header family. Preserve
all target physical header words. Not proof of identical live physics.
"""
from collections import defaultdict
from hashlib import sha256
from pc_breakable_collision_header_routes import key, PC_COLLISION_CLASS
from pc_breakable_collision_inactive_uv import ROUTES, TAIL_A
from pc_breakable_collision_split_header import authenticate_split_reader
from pc_breakable_duplicate_texture_routes import possible_routes

USA_IMAGE = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
USA_CODE = (
    (0x825dd628, 0x825dd67c, "f0d524246549d05fd13cdeb22a5fbfa3c64320eb7bbc506925f17041beab7462"),
    (0x82642210, 0x82642264, "d2f290ef6f6e7fae2abbcaa70b894a85957de33a07a1c3a39cac0ee01db42d12"),
)
FAMILY = (0, 0, 0xffffffff, 0, 1)


def authenticate_source(image):
    return sha256(image).hexdigest() == USA_IMAGE and all(
        sha256(image[a-0x82000000:b-0x82000000]).hexdigest() == pin
        for a, b, pin in USA_CODE)


def family(source):
    k = key(source)
    return k[:5] if k is not None and k[:5] == FAMILY else None


class CollisionFamilyRoutes:
    def __init__(self, pc_image, source_image):
        if not authenticate_split_reader(pc_image) or not authenticate_source(source_image):
            raise ValueError("original collision factory identity")
        self.observations = defaultdict(list)
        self.rendered_names = set()

    def observe(self, model, source, native, source_role, native_role):
        if family(source) is None or source_role or source['name'].lower() != native['name'].lower():
            return
        if native_role:
            self.rendered_names.add(source['name'].lower())
            return
        diff = frozenset(i for i in range(8) if source['w'][i] != native['w'][i])
        self.observations[model].append((possible_routes(source, native), diff))

    def select(self, source, role):
        name = source['name'].lower()
        if (family(source) is None or role or b'collision' not in name or
                name in self.rendered_names or len(self.observations) < 2):
            return set(), set()
        # Every original unrendered observation is a veto unless it has
        # exactly one of the observed native bodies and changes only the
        # separately read float/physical header fields. No extrapolation
        # to another source class, header prefix, or rendered surface.
        obs = [p for v in self.observations.values() for p in v]
        if any(len(o) != 1 or not o <= ROUTES or diff - {3, 6, 7} for o, diff in obs):
            return set(), set()
        witness = {route: set() for route in ROUTES}
        for model, pairs in self.observations.items():
            for o, _ in pairs:
                witness[next(iter(o))].add(model)
        if any(len(models) < 2 for models in witness.values()):
            return set(), set()
        return {(PC_COLLISION_CLASS, (), None, TAIL_A)}, set(self.observations)
