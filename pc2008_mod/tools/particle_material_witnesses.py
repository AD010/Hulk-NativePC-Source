"""Derive native material projections from exact non-material graph witnesses.

A projection reproduces the retail PC material tuple, not the Xbox shader's
additional texture layers. Never infer a mapping from texture IDs alone.
"""
from collections import defaultdict
import struct
from particle_codec import R, record


class Trace(R):
    def __init__(self, raw, order):
        super().__init__(raw, order)
        self.fields = []

    def read(self, fmt):
        offset = self.at
        value = super().read(fmt)
        self.fields.append((offset, fmt, value))
        return value


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def inspect(raw, key, order):
    _, parsed = record(raw, key, order)
    start = raw.index(0, 6) + 1
    trace = Trace(raw[start:], order)
    trace.parse()
    result = []
    for a, b, n in trace.graphs:
        roots = [(s, t) for s, t in trace.roots if a <= s < t <= b]
        if not roots:
            continue
        need(len(roots) == 1, 'multiple material roots in graph')
        s, t = roots[0]
        fields = [(fmt, v) for o, fmt, v in trace.fields if s <= o < t]
        word = 36 if order == '>' else 33
        material = (fields[0][1] & 0xff800000, fields[32][1],
                    tuple(v for _, v in fields[33:36]) if order == '>' else (),
                    fields[word][1])
        signature = (n, tuple((fmt, v) for o, fmt, v in trace.fields if a <= o < s),
                     tuple(fields[1:33] + fields[word+1:]),
                     tuple((fmt, v) for o, fmt, v in trace.fields if t <= o < b))
        result.append((material, signature, s))
    need([m for m, _, _ in result] == [(f & 0xff800000,t,e,w) for f,t,e,w in parsed.materials],
         'material trace ownership/order')
    return trace, result


def derive(pc, xb):
    """Only equal complete graph fields within the same resource ID qualify."""
    evidence = defaultdict(set)
    witnesses = []
    for key in sorted(pc.keys() & xb.keys()):
        _, p = inspect(pc[key], key, '<')
        _, x = inspect(xb[key], key, '>')
        for pm, ps, po in p:
            for xm, xs, xo in x:
                if ps == xs:
                    evidence[xm].add(pm)
                    witnesses.append({'id':key,'pc_offset':po,'xbox_offset':xo,
                                      'source':xm,'native':pm})
    need(len(witnesses) == 32 and len(evidence) == 17 and all(len(v)==1 for v in evidence.values()),
         'original material graph witness census')
    return {k:next(iter(v)) for k,v in evidence.items()}, witnesses


def convert(raw, key, mapping, flags, textures, sounds):
    trace, roots = inspect(raw,key,'>')
    need(all(s in sounds for s in trace.sounds), 'missing PC sound reference')
    replacements = {}; projected = []
    for material, _, offset in roots:
        f,t,extra,w = material
        if material in mapping:
            native = mapping[material];kind = 'retail_graph_witness'
        else:
            need(extra==(0,0,0) and w==0 and f in flags, 'unwitnessed material projection')
            native=(f,t,(),0);kind='previous_zero_extension_policy'
        nf,nt,ne,nw=native
        need(nf in flags and nt in textures and not ne and nw==0,
             'native material reference or flags missing')
        replacements[offset]=nf
        replacements[offset+132]=nt
        replacements[offset+148]=nw
        projected.append({'source':material,'native':native,'policy':kind})
    # Typed read trace preserves every field outside the three material
    # scalars and the 12-byte Xbox-only extension. No arbitrary byte swap.
    omitted={o+i for _,_,o in roots for i in (136,140,144)}
    body=bytearray()
    for o,fmt,v in trace.fields:
        if o in omitted:
            need(fmt=='I','material extension field width');continue
        if o in replacements:
            need(fmt=='I','material scalar field width');v=replacements[o]
        body.extend(struct.pack('<'+fmt,*(v if isinstance(v,tuple) else (v,))))
    start=raw.index(0,6)+1
    payload=b'\x01\0\0\0\0\0'+raw[6:start]+body
    native_trace,native_roots=inspect(payload,key,'<')
    need(native_trace.classes==trace.classes and native_trace.types==trace.types and native_trace.sounds==trace.sounds,
         'native graph census')
    need([m for m,_,_ in native_roots]==[r['native'] for r in projected] and
         [s for _,s,_ in native_roots]==[s for _,s,_ in roots], 'native non-material graph drift')
    return payload, projected
