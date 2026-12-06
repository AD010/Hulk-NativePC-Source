"""Original stage-local legacy material evidence, not Xbox shader parity.

The stage graph is read from the pinned HSM3BST1 source bank; replay also
roundtrips all 818 actual QuickData records against the typed metadata.
Only actual original PC model counterparts supply material witnesses.
No stage-local inference is made from a previously converted model.
"""
from collections import defaultdict
import struct
from pc_breakable_collision_split_header import authenticate_split_reader
from pc_breakable_counted_texture_routes import select_counted_route
from pc_breakable_diffuse_parameter_routes import sha, require

BANK_SHA = '8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538'


def stage_siblings(bank, original_pc_ids):
    require(sha(bank) == BANK_SHA and bank[:8] == b'HSM3BST1' and len(bank) == 174840,
            'source stage catalog')
    require(struct.unpack_from('<4I', bank, 8) == (1, 818, 1709, 0), 'stage catalog counts')
    out = defaultdict(set)
    end = 0
    for i in range(818):
        q, first, count, extent = struct.unpack_from('<4I', bank, 24 + i*80)
        require(q and first == end and 0 < count <= 1709-first and extent, 'source stage range')
        end += count
        models = {struct.unpack_from('<I', bank, 24+818*80+64*j+4)[0] for j in range(first,end)}-{0}
        for model in models:
            out[model].update((models & original_pc_ids)-{model})
    require(end == 1709, 'source stage coverage')
    return out


def header(a):
    return a['w'][:3]+a['w'][4:8]


def exact_material(a, b, ar, br):
    return (a['name'].lower() == b['name'].lower() and a['class_id'] == b['class_id'] and
            a['body'] == b['body'] and a['ids'] == b['ids'] and a['tail'] == b['tail'] and
            ar == br and header(a) == header(b))


class StageLocalRoutes:
    def __init__(self, image, bank, pc_ids, source_names, native_names):
        require(authenticate_split_reader(image), 'original separate material reader')
        self.siblings = stage_siblings(bank, pc_ids)
        self.source_names, self.native_names = source_names, native_names

    def select(self, model, a, ar, pairs):
        # For this new route only, demand a rendered surface and the named
        # texture parameter mapping, not the generic texture-ID fallback.
        if not ar:
            return None
        observed = []
        for w in sorted(self.siblings.get(model, ())):
            if w not in pairs:
                return None
            xs, ps, xu, pu = pairs[w]
            same = [i for i,b in enumerate(xs) if exact_material(a,b,ar,xu[i])]
            if not same:
                continue
            # Ambiguous duplicate same-name surfaces are not admissible.
            native = [j for j,c in enumerate(ps) if c['name'].lower() == a['name'].lower()]
            if len(same) != 1 or len(native) != 1 or not pu[native[0]]:
                return None
            b, c = xs[same[0]], ps[native[0]]
            route = select_counted_route(b,c,self.source_names,self.native_names)
            if route is None:
                return None
            observed.append((w,route))
        options = {r for _,r in observed}
        if len(options) != 1:
            return None
        return (56,), next(iter(options)), {w for w,_ in observed}
