"""Cross-platform authored emitter material witnesses, weaker than equal graphs.

Require same resource, unique emitter identity/time and same base texture.
Accept only unambiguous, repeated projections with unchanged high flags.
This preserves the PC authoring policy, not Xbox multilayer rendering.
"""
from collections import Counter, defaultdict
import struct
from particle_material_witnesses import inspect, need


def emitters(raw,key,order):
    trace,roots=inspect(raw,key,order);result={};duplicates=set()
    for mat,sig,offset in roots:
        owner=[(a,b,n) for a,b,n in trace.graphs if a<=offset<b]
        need(len(owner)==1,'emitter graph ownership');a,b,n=owner[0]
        need(a>=16,'emitter graph header extent')
        ident,kind,time,count=struct.unpack_from(order+'4I',trace.b,a-16)
        need(kind==1 and count==n,'emitter graph identity')
        k=(ident,time)
        if k in result:duplicates.add(k)
        result[k]=(mat,sig)
    return {k:v for k,v in result.items() if k not in duplicates}


def derive(pc,xb,exact):
    observed=defaultdict(set);witnesses=defaultdict(list);counts=Counter()
    for key in sorted(pc.keys()&xb.keys()):
        p=emitters(pc[key],key,'<');x=emitters(xb[key],key,'>')
        for ident in sorted(p.keys()&x.keys()):
            pm,ps=p[ident];xm,xs=x[ident];counts['paired']+=1
            if pm[1]!=xm[1]:counts['texture_diff']+=1;continue
            if pm[0]!=xm[0]:counts['flags_diff']+=1
            observed[xm].add(pm)
            witnesses[xm].append({'id':key,'emitter_id':ident[0],'time_bits':ident[1],'whole_graph_equal':ps==xs})
    need(counts=={'paired':541,'texture_diff':74,'flags_diff':6} and len(observed)==83 and sum(len(v)==1 for v in observed.values())==81,'original emitter witness census')
    extra,proofs=select_repeated(observed,witnesses,exact)
    return extra,proofs,dict(counts)


def select_repeated(observed,witnesses,exact):
    extra={};proofs=[]
    for src,destinations in sorted(observed.items()):
        if src in exact or len(destinations)!=1:continue
        dest=next(iter(destinations));rows=witnesses[src]
        if len({r['id'] for r in rows})<2 or dest[:2]!=src[:2] or dest[2:]!=((),0):continue
        extra[src]=dest;proofs.append({'source':src,'native':dest,'witnesses':rows})
    return extra,proofs
