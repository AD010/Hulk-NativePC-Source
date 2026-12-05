"""Offline collision material candidate using original inactive UV branches.

PC material loader 005d7b2f..005d7bdc and generic updater
005d6b3a..005d6d4d: the differing UV scale and atlas byte are behind
zero flags +64/+6e. Preserve a real observed native wire body; never
normalize a rendered, textured, active-UV or unfamiliar material.
This proves those scoped parameter writes, not live physics parity.
"""
from collections import defaultdict
from hashlib import sha256
from pc_breakable_collision_header_routes import key, PC_COLLISION_CLASS
from pc_breakable_duplicate_texture_routes import possible_routes

# The two exact zero-extra-texture native bodies observed in retail MODELS.
TAIL_A = bytes.fromhex('0000803f0000803f0000000000000000000000000000000000000000000000000101800000803f0000803f0000803f0000')
TAIL_B = bytes.fromhex('0000803f000000000000000000000000000000000000000000000000000000000100800000803f0000803f0000803f0000')
ROUTES = frozenset((PC_COLLISION_CLASS, (), None, t) for t in (TAIL_A, TAIL_B))


# Exact retail PC code intervals: factory registration, constructor,
# material deserializer and generic material updater. These are scoped
# witnesses, not a proof that all possible game consumers are identical.
PC_IMAGE = '6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
CODE = (
    (0x596e25, 0x596e4d, '01b78836a5e237cc7b3b1cbc17a6d83a631e0db8accacc3825e026137b2b9d01'),
    (0x5c6cd8, 0x5c6d3a, '7e543079817a515472b425dde7d4864146c90135d0bb26e21920535ea345ca24'),
    (0x5d77fb, 0x5d7c17, 'c33cdfb5ff0bfd029e34eefea0275d0e2b22251d5e8b40d2015b055bcbb7f51d'),
    (0x5d6b24, 0x5d6d9e, '7124617cc4a3308fbd23cd2f37088e3f2f8a1e72d459535673c4a4057ac8746e'),
)


def authenticate_pc_image(image):
    return sha256(image).hexdigest() == PC_IMAGE and all(
        sha256(image[a-0x400e00:b-0x400e00]).hexdigest() == pin for a,b,pin in CODE)


class InactiveCollisionUVRoutes:
    def __init__(self, image):
        if not authenticate_pc_image(image):
            raise ValueError("original PC inactive UV code identity")
        self.observations = defaultdict(lambda: defaultdict(list))

    def observe(self, model, source, native, source_role, native_role):
        k = key(source)
        if (k is None or source_role or native_role or
                source['name'].lower() != native['name'].lower() or
                source['w'][:8] != native['w'][:8]):
            return
        options = possible_routes(source, native)
        self.observations[k][model].append(options)

    def select(self, source, role):
        k = key(source)
        if k is None or role:
            return set(), set()
        rows = self.observations.get(k, {})
        if len(rows) < 2:
            return set(), set()
        observations = [v for group in rows.values() for v in group]
        if any(len(v) != 1 or not v <= ROUTES for v in observations):
            return set(), set()
        observed = set.union(*observations)
        # Only resolve this exact two-body ambiguity. Other cases use existing
        # rules. Choose an observed original body, not a fabricated new tail.
        if observed != ROUTES:
            return set(), set()
        return {(PC_COLLISION_CLASS, (), None, TAIL_A)}, set(rows)
