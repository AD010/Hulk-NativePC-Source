"""Lower the remaining authenticated SPIRV-Cross PS3 control-flow patterns.
These are candidate transformations, not evidence of in-game equivalence.
"""
import re


def lower_cube_index(hlsl):
    # SPIR-V OpConvertFToU and a two-element local array read. For every
    # defined array index (truncated uint 0 or 1), this selects exactly
    # the same element. Out-of-bounds source accesses are undefined.
    # Do not replace a texture sample, array write or a larger array.
    array_names=set(re.findall(r'\bfloat3 (_\d+)\[2\]\s*=',hlsl))
    pattern=re.compile(r'(texCUBE\(\s*\w+,\s*)(_\d+)\[uint\((_\d+\.[xyzw])\)\](\s*\))')
    count=0
    def select(m):
        nonlocal count
        if m[2] not in array_names:
            return m[0]
        count+=1
        return m[1]+'('+m[3]+' < 1.0f ? '+m[2]+'[0] : '+m[2]+'[1])'+m[4]
    return pattern.sub(select,hlsl),count


def matching_brace(text,start):
    depth=0
    for i in range(start,len(text)):
        if text[i]=='{': depth+=1
        elif text[i]=='}':
            depth-=1
            if depth==0:return i
    return None


def lower_dispatch_switch(hlsl):
    # The generated dispatcher has an infinite outer loop and a switch
    # immediately followed by a loop break. Each case is a scoped block
    # ending in continue or break (no fallthrough). A switch-break and
    # the subsequent loop-break are therefore equivalent to a loop-break.
    # A continue already targets the outer loop. No flag or branch is lost.
    clean=re.sub(r'//[^\n]*|/\*[\s\S]*?\*/',lambda m:' '*len(m[0]),hlsl)
    if re.search(r'["\']',clean):
        return hlsl,0
    switches=list(re.finditer(r'\bswitch\s*\(\s*(_\d+)\s*\)\s*\{',clean))
    if len(switches)!=1:return hlsl,0
    sw=switches[0];start=sw.end()-1;end=matching_brace(clean,start)
    if end is None:return hlsl,0
    loops=list(re.finditer(r'\bfor\s*\(\s*;\s*;\s*\)\s*\{',clean[:sw.start()]))
    if len(loops)!=1:return hlsl,0
    loop=loops[0];loop_end=matching_brace(clean,loop.end()-1)
    if loop_end is None or not end<loop_end or not re.fullmatch(r'\s*break;\s*',clean[end+1:loop_end]):
        return hlsl,0
    # No enclosing branch/nested block between the outer loop and switch.
    if any(c in clean[loop.end():sw.start()] for c in '{}'):
        return hlsl,0
    cursor=start+1;cases=[];seen=set();default=False
    while cursor<end:
        ws=re.match(r'\s*',clean[cursor:end]);cursor+=ws.end()
        if cursor==end:break
        label=re.match(r'(?:case\s+(\d+)u\s*:|default\s*:)\s*\{',clean[cursor:end])
        if not label or default:return hlsl,0
        key=label[1]
        if key is None:default=True
        elif key in seen or int(key)>65535:return hlsl,0
        else:seen.add(key)
        first=cursor+label.end()-1;last=matching_brace(clean,first)
        if last is None or last>=end:return hlsl,0
        body=clean[first+1:last]
        if re.search(r'\b(?:for|while|do|switch|case|default)\b',body):
            return hlsl,0
        if not re.search(r'\b(?:break|continue)\s*;\s*$',body):
            return hlsl,0
        cases.append((key,hlsl[first:last+1]));cursor=last+1
    if not default or len(cases)<2 or cases[0][0] is None:return hlsl,0
    selector=sw[1]
    result=[]
    for i,(key,body) in enumerate(cases):
        condition=('if' if i==0 else 'else if')+' ('+selector+' == '+key+'u)' if key is not None else 'else'
        result.append(condition+' '+body)
    return hlsl[:sw.start()]+'\n'.join(result)+hlsl[end+1:],1
