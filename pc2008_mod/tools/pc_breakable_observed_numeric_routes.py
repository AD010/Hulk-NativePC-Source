"""Aggregate original LowOpaque witnesses across known scalar pairs.

No extrapolation to a new scalar pair. The original Xbox material body and
all authored numeric fields remain in WIR2. The route describes the original
legacy projection only, not the Xbox effect or its lighting equivalence.
"""
from collections import defaultdict
import struct
from pc_breakable_diffuse_parameter_routes import authenticate_pc, require, sha, WIR2_SHA

CLASSES = (0x4d82b383, 0x09c92d4f)
NATIVE_CLASS = 0xbb1a407d
NUMERIC = ((0xb3c351c5, 3), (0x212f09d2, 1), (0x4f7fd53f, 1))


def authenticate_numeric(image, effect, wire):
    require(authenticate_pc(image, effect) and sha(wire) == WIR2_SHA, 'original material identity')
    require(wire[:8] == b'HSM3WIR2' and struct.unpack_from('<II', wire, 8) == (2, 11622), 'authored catalog identity')
    d = effect[3827:3827+84]
    names = struct.unpack_from('<7I', d, 28)
    require(all(name not in names for name, _ in NUMERIC[1:]), 'legacy descriptor scalar exclusion')
    at = 16
    count = defaultdict(int)
    rows = {}
    while at < len(wire):
        require(at+40 <= len(wire), 'authored header')
        model, ordinal, cls, effect_id, key, slots, h0, h1, n, nt = struct.unpack_from('<10I', wire, at)
        at += 40
        require(n <= slots <= 512 and at+36*n <= len(wire), 'authored extent')
        fs = [struct.unpack_from('<9I', wire, at+36*i) for i in range(n)]
        at += 36*n
        if cls not in CLASSES:
            continue
        numeric = [f for f in fs if f[1] == 0]
        require(tuple((f[3], f[2]) for f in numeric) == NUMERIC and all(f[1] in (0, 1) for f in fs), 'source numeric descriptor')
        bits = tuple(v for f in numeric for v in f[5:5+f[2]])
        require((model, ordinal) not in rows, 'source identity')
        rows[model, ordinal] = (cls, key, struct.pack('>5I', *bits))
        count[cls] += 1
    require(at == len(wire) and all(count[c] for c in CLASSES), 'source numeric census')
    return rows


def keys(a, role):
    if a['class_id'] not in CLASSES or len(a['tail']) != 20 or not role:
        return []
    w = a['w']
    common = (a['class_id'], a['body'][:8], len(a['ids']), a['tail'][:12], w[:3]+w[4:8], role)
    return [(40, *common, a['name'].lower()), (41, *common)]


class ObservedNumericRoutes:
    def __init__(self, image, effect, wire):
        self.rows = authenticate_numeric(image, effect, wire)
        self.routes = defaultdict(set)
        self.bad = defaultdict(set)
        self.witnesses = defaultdict(set)
        self.values = defaultdict(set)

    def verify(self, model, ordinal, a):
        if a['class_id'] not in CLASSES:
            return
        require(self.rows.get((model, ordinal)) == (a['class_id'], a['w'][9], a['tail']), 'original scalar payload identity')

    def observe(self, model, ordinal, a, b, ar, br, route):
        if a['name'].lower() != b['name'].lower() or bool(ar) != bool(br) or a['w'][:3]+a['w'][4:8] != b['w'][:3]+b['w'][4:8]:
            return
        self.verify(model, ordinal, a)
        for key in keys(a, ar):
            if route is None or route[0] != NATIVE_CLASS:
                self.bad[key].add(model)
            else:
                self.routes[key].add(route)
                self.witnesses[key].add(model)
                self.values[key].add(a['tail'][12:])

    def select(self, model, ordinal, a, role):
        self.verify(model, ordinal, a)
        for key in keys(a, role):
            rs = self.routes.get(key, set())
            ws = self.witnesses.get(key, set())
            vs = self.values.get(key, set())
            if len(rs) == 1 and not self.bad.get(key) and len(ws) >= 3 and len(vs) >= 2 and a['tail'][12:] in vs:
                return key[0], set(rs), set(ws)
        return None, set(), set()
