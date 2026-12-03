"""Acyclic specialization of the pinned SPIRV-Cross dispatcher.

Proves the generated state transitions are forward-only before removing
the outer loop. A switch with backward/unknown edges remains unsupported.
"""
import re

from sm3_pixel_control_flow import matching_brace


def lower_acyclic_dispatch(hlsl):
    clean=re.sub(r'//[^\n]*|/\*[\s\S]*?\*/',lambda m:' '*len(m[0]),hlsl)
    if re.search(r'["\']',clean):return hlsl,0
    sws=list(re.finditer(r'\bswitch\s*\(\s*(_\d+)\s*\)\s*\{',clean))
    if len(sws)!=1:return hlsl,0
    sw=sws[0];state=sw[1];start=sw.end()-1;end=matching_brace(clean,start)
    loops=list(re.finditer(r'\bfor\s*\(\s*;\s*;\s*\)\s*\{',clean[:sw.start()]))
    if end is None or len(loops)!=1:return hlsl,0
    loop=loops[0];loop_end=matching_brace(clean,loop.end()-1)
    if loop_end is None or not end<loop_end or not re.fullmatch(r'\s*break;\s*',clean[end+1:loop_end]):
        return hlsl,0
    # All per-iteration locals are uninitialized declarations; do not hoist
    # initializers, side effects, or control flow out of an actual loop.
    prefix=clean[loop.end():sw.start()]
    if not re.fullmatch(r'\s*(?:(?:float[234]?|bool[234]?|int[234]?|uint[234]?)\s+_\d+;\s*)*',prefix):
        return hlsl,0
    init=re.search(r'\buint\s+'+state+r'\s*=\s*(\d+)u;\s*$',clean[:loop.start()])
    if not init:return hlsl,0
    entry=int(init[1]);cursor=start+1;cases=[];seen=set();default=None
    while cursor<end:
        cursor+=re.match(r'\s*',clean[cursor:end]).end()
        if cursor==end:break
        label=re.match(r'(?:case\s+(\d+)u\s*:|default\s*:)\s*\{',clean[cursor:end])
        if not label or default is not None:return hlsl,0
        first=cursor+label.end()-1;last=matching_brace(clean,first)
        if last is None or last>=end:return hlsl,0
        body=clean[first+1:last]
        if re.search(r'\b(?:for|while|do|switch|case|default|return|goto)\b',body):
            return hlsl,0
        if not re.search(r'\b(?:break|continue)\s*;\s*$',body):return hlsl,0
        if label[1] is None:
            default=body
        else:
            k=int(label[1])
            if k>=65536 or k in seen or (cases and k<=cases[-1][0]):return hlsl,0
            seen.add(k);cases.append((k,first,last,body))
        cursor=last+1
    if not cases or entry!=cases[0][0] or default is None:return hlsl,0
    # State is assigned a literal through one SSA-like temporary, followed
    # only by simple copies and the dispatch continue. Every edge must go
    # forward to a known case; there is no fallthrough or reachable default.
    transition=re.compile(r'\b(_\d+)\s*=\s*(\d+)u;\s*((?:_\d+\s*=\s*_\d+;\s*)*?)'
                          +re.escape(state)+r'\s*=\s*\1;\s*continue;')
    output=[];edges=[]
    for k,first,last,body in cases:
        ts=list(transition.finditer(body))
        if (len(ts)!=len(re.findall(r'\bcontinue\s*;',body)) or
                len(ts)!=len(re.findall(r'\b'+state+r'\b',body))):
            return hlsl,0
        for t in ts:
            target=int(t[2])
            if target<=k or target not in seen or t[1]==state:return hlsl,0
            if re.search(r'\b(?:'+t[1]+'|'+state+r')\b',t[3]):return hlsl,0
            edges.append((k,target))
        # In the original, a switch break immediately exits the outer loop.
        # Use a sentinel to skip all later cases. Original continue exits the
        # single-iteration scope, retaining the already assigned next state.
        original=hlsl[first+1:last]
        original=re.sub(r'\bbreak\s*;',state+' = 65536u; break;',original)
        original=re.sub(r'\bcontinue\s*;','break;',original)
        output.append('if ('+state+' == '+str(k)+'u) { do {'+original+'} while(false); }')
    if not edges:return hlsl,0
    replacement='{\n'+hlsl[loop.end():sw.start()]+'\n'+'\n'.join(output)+'\n}'
    return hlsl[:loop.start()]+replacement+hlsl[loop_end+1:],len(edges)
