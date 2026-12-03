"""Native D3D9 vertex-texture alternative for a dynamic 256-float4 bank.

Only the exact SPIRV-Cross bank declaration and its read-only index
expressions are replaced. The ASI must provide the identical logical
256-register image in A32B32G32R32F, with point sampling at texel centres.
No assumption about unused tail registers or bone-index bounds.
"""
import re

DECL=re.compile(r'cbuffer type_HulkVertexConstants\s*:\s*register\(b1\)\s*\{\s*float4 HulkVertexConstants_HulkVertexFloats\[256\]\s*:\s*packoffset\(c0\);\s*\};')
BANK='HulkVertexConstants_HulkVertexFloats'
SAMPLER='HulkSM3_VertexConstantTexture'


def lower_bank_texture(hlsl):
    matches=list(DECL.finditer(hlsl))
    if len(matches)!=1 or re.search(r'\b'+SAMPLER+r'\b',hlsl):
        return hlsl,0
    # The authenticated dynamic VS family has no other vertex samplers.
    # Refuse other families rather than silently displace their bindings.
    if re.search(r'\bsampler(?:1D|2D|3D|CUBE)?\b|\bTexture(?:1D|2D|3D|Cube)\b',hlsl):
        return hlsl,0
    original=matches[0]
    text=hlsl[:original.start()]+hlsl[original.end():]
    pattern=re.compile(r'\b'+BANK+r'\[')
    cursor=0;parts=[];count=0;dynamic=0
    for m in pattern.finditer(text):
        if m.start()<cursor:return hlsl,0
        at=m.end();depth=1
        while at<len(text) and depth:
            if text[at]=='[':depth+=1
            elif text[at]==']':depth-=1
            at+=1
        if depth:return hlsl,0
        expr=text[m.end():at-1].strip()
        if not expr or not re.fullmatch(r'[A-Za-z0-9_+\-*/().,\s]+',expr):
            return hlsl,0
        # A constant or a pure integer expression may be read. Reject
        # assignments, increment/decrement, nested array access and writes.
        if '++' in expr or '--' in expr or re.match(r'\s*(?:[+\-*/]?=|\+\+|--)',text[at:]):
            return hlsl,0
        if expr.isdigit():
            if not 0<=int(expr)<256:return hlsl,0
        else:dynamic+=1
        parts.extend((text[cursor:m.start()],'HulkSM3_ReadVertexConstant('+expr+')'))
        cursor=at;count+=1
    parts.append(text[cursor:])
    result=''.join(parts)
    if not count or not dynamic or re.search(r'\b'+BANK+r'\b',result):
        return hlsl,0
    prefix=('sampler2D '+SAMPLER+' : register(s3);\n'
            'float4 HulkSM3_ReadVertexConstant(int index) {\n'
            '    return tex2Dlod('+SAMPLER+', float4((float(index)+0.5f)*(1.0f/256.0f), 0.5f, 0.0f, 0.0f));\n'
            '}\n')
    return prefix+result,count
