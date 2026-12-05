"""Offline collision material selection with separately serialized headers.

A material-only compatibility witness, NOT evidence of runtime equivalence
of the physical flags in a surface header. Keep all source header words.
"""
from collections import defaultdict
from hashlib import sha256
from pc_breakable_collision_header_routes import key, PC_COLLISION_CLASS
from pc_breakable_collision_inactive_uv import authenticate_pc_image, ROUTES, TAIL_A
from pc_breakable_duplicate_texture_routes import possible_routes

HEADER_READER = (0x5b37c5, 0x5b3838, '0056b6bce45d156330085b00e29d1282992af50ffdd513a570862f92de5e2cc5')
FACTORY_READER = (0x5c6b82, 0x5c6c4c, 'b2b8df254c8393a5ce99971043a8c66cb445ace66aa3c62bfbb9a8cb7b5b9888')


def authenticate_split_reader(image):
    # The original surface reader reads the eight header fields, then
    # passes only the stream to the class-ID factory. It does NOT pass
    # the stored physical flags as material factory arguments.
    return authenticate_pc_image(image) and all(
        sha256(image[a-0x400e00:b-0x400e00]).hexdigest() == h
        for a, b, h in (HEADER_READER, FACTORY_READER))


class SplitHeaderCollisionRoutes:
    def __init__(self, image):
        if not authenticate_split_reader(image):
            raise ValueError('original split surface/material reader identity')
        self.observations = defaultdict(lambda: defaultdict(list))
        self.rendered_names = defaultdict(set)

    def observe(self, model, source, native, source_role, native_role):
        k = key(source)
        if k is None or source_role or source['name'].lower() != native['name'].lower():
            return
        if native_role:
            # A same-name rendered counterpart is not a collision-only
            # pair; also veto that particular name for target selection.
            self.rendered_names[k].add(source['name'].lower())
            return
        diff = frozenset(i for i in range(8) if source['w'][i] != native['w'][i])
        opts = possible_routes(source, native)
        self.observations[k][model].append((opts, diff, native['w'][6]))

    def select(self, source, role):
        k = key(source)
        if k is None or role or source['name'].lower() in self.rendered_names[k]:
            return set(), set()
        rows = self.observations.get(k, {})
        if len(rows) < 2:
            return set(), set()
        values = [p for v in rows.values() for p in v]
        # All unreferenced original pairs must agree on the separate native
        # header word 6 and one of the two proven inactive-UV wire bodies.
        # Do not choose arbitrary tails or infer a general flag transform.
        if (any(len(o) != 1 or not o <= ROUTES or d - {3, 6} for o, d, _ in values)
                or len({w for _, _, w in values}) != 1
                or not any(6 in d for _, d, _ in values)):
            return set(), set()
        options = set.union(*(o for o, _, _ in values))
        chosen = next(iter(options)) if len(options) == 1 else (PC_COLLISION_CLASS, (), None, TAIL_A)
        return {chosen}, set(rows)
