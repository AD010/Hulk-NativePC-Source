"""Lower exact SPIRV-Cross SM3 incompatibilities, with an explicit new host ABI.
No guessing of packed uints as floats, implicit zero flags or runtime approval.
"""
import re

FLAGS = {
    'HulkSharedConstants_g_SwappedTexcoords': 'Swap',
    'HulkSharedConstants_g_SpecFlags': 'Spec',
    'HulkSharedConstants_g_Booleans': 'Bool',
}


# Exact USAGE_LOCATIONS from pinned AD010/XenosRecomp ad4c2f99db86.
# Location 15 is deliberately absent: POSITION1 and TEXCOORD7 alias there.
INPUT_SEMANTICS = {
    0:'POSITION0',1:'NORMAL0',2:'TANGENT0',3:'BINORMAL0',
    4:'TEXCOORD0',5:'TEXCOORD1',6:'TEXCOORD2',7:'TEXCOORD3',
    8:'COLOR0',9:'BLENDINDICES0',10:'BLENDWEIGHT0',11:'COLOR1',
    12:'TEXCOORD4',13:'TEXCOORD5',14:'TEXCOORD6',
}


def native_vertex_semantics(hlsl):
    """Only the generated VS input struct, never varying output semantics."""
    pattern=re.compile(r'(struct SPIRV_Cross_Input\s*\{)([^{}]*)(\};)')
    found=list(pattern.finditer(hlsl))
    if not found:
        return hlsl, []
    if len(found)!=1:
        raise ValueError('ambiguous generated vertex input structure')
    original=found[0]
    fields=re.compile(r'\b(float[234]?|uint[234]?|int[234]?) (in_var_ATTRIB(\d+)) : TEXCOORD(\d+);')
    rows=[]
    def replace(match):
        ty,name,location,semantic_index=match.groups()
        slot=int(location)
        if slot!=int(semantic_index) or slot>15 or any(r['location']==slot for r in rows):
            raise ValueError('unexpected generated vertex input identity')
        target=INPUT_SEMANTICS.get(slot)
        rows.append({'location':slot,'semantic':target,
                     'requires_original_declaration_witness':target is None,'type':ty})
        return ty+' '+name+' : '+target+';' if target else match[0]
    body=fields.sub(replace,original[2])
    return hlsl[:original.start(2)]+body+hlsl[original.end(2):],rows


def signed_normal(word):
    """XenosRecomp tfetchR11G11B10 signed 11/11/10, before later math."""
    if type(word) is not int or not 0 <= word <= 0xffffffff:
        raise ValueError('packed normal must be a uint32')
    fields = ((word & 2047, 1024), ((word >> 11) & 2047, 1024),
              ((word >> 22) & 1023, 512))
    return tuple((v - 2*s if v & s else v)/s for v, s in fields) + (0.0,)


def packed_expression(name):
    n = name+'.x'
    return ('float4(((('+n+' & 1024u) != 0u) ? (-1.0f) : 0.0f) + '
            '(float('+n+' & 1023u) * 0.0009765625f), '
            '((('+n+' & 2097152u) != 0u) ? (-1.0f) : 0.0f) + '
            '(float(('+n+' >> 11u) & 1023u) * 0.0009765625f), '
            '((('+n+' & 2147483648u) != 0u) ? (-1.0f) : 0.0f) + '
            '(float(('+n+' >> 22u) & 511u) * 0.001953125f), 0.0f)')


# These are the exact FP32 bounds emitted by the pinned translator.
# Bind the bit pattern from the host; never replace it with a smaller limit.
F32_MAX_LITERAL = '3.4028234663852885981170418348452e+38f'
SIZE_HELPER = '''uint2 spvTextureSize(Texture2D<float4> Tex, uint Level, out uint Param)
{
    uint2 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, Param);
    return ret;
}'''


def lower_pixel_queries(hlsl, contract, finite_limit=False):
    # Only known mip-zero queries with an unused mip-count out parameter.
    # D3D9 must get these dimensions from the bound texture's level 0.
    query = re.compile(r'float2\(spvTextureSize\(HulkTexture2D_s(\d+), uint\(0\), (_\d+_dummy_parameter)\)\)')
    calls = list(query.finditer(hlsl))
    if hlsl.count(SIZE_HELPER)==1 and calls:
        residual = query.sub('',hlsl.replace(SIZE_HELPER,''))
        slots = sorted({int(m[1]) for m in calls})
        params = [m[2] for m in calls]
        valid = ('spvTextureSize' not in residual and len(set(params))==len(params)
                 and all(0<=s<16 for s in slots))
        for m in calls:
            decl = 'uint '+m[2]+';'
            valid = valid and residual.count(decl)==1
            residual = residual.replace(decl,'')
            valid = valid and not re.search(r'\b'+m[2]+r'\b',residual)
        if valid and all(not re.search(r'\bHulkSM3_TextureSize'+str(s)+r'\b',hlsl) for s in slots):
            hlsl = hlsl.replace(SIZE_HELPER,'')
            for p in params:
                hlsl=hlsl.replace('uint '+p+';','')
            hlsl=query.sub(lambda m:'HulkSM3_TextureSize'+m[1],hlsl)
            hlsl=''.join('uniform float2 HulkSM3_TextureSize'+str(s)+';\n' for s in slots)+hlsl
            contract['texture_dimensions']=[{'uniform':'HulkSM3_TextureSize'+str(s),
                'source_texture_slot':s,'mip':0,'components':['width','height']} for s in slots]
    if finite_limit and F32_MAX_LITERAL in hlsl and not re.search(r'\bHulkSM3_FloatMax\b',hlsl):
        # Preserve the mathematical bound, including negative occurrences.
        # This also prevents FXC from constant-folding intermediate overflow.
        hlsl=hlsl.replace(F32_MAX_LITERAL,'HulkSM3_FloatMax')
        hlsl='uniform float HulkSM3_FloatMax;\n'+hlsl
        contract['float_max_bits']='0x7f7fffff'
    return hlsl


def lower(hlsl, stage, finite_limit=False):
    if stage not in (1, 2):
        raise ValueError('invalid stage')
    hlsl = hlsl.replace('\r\n', '\n')
    contract = {'front_face': False, 'vpos_xy_only': False,
                'host_scalar_flags': [], 'predecoded_vertex_inputs': [], 'numeric_vertex_inputs': [], 'native_vertex_semantics': [], 'texture_dimensions': [], 'float_max_bits': None}
    # D3D9 VFACE is a signed scalar, not a D3D10 bool. Keep both sides.
    decl = 'bool gl_FrontFacing : SV_IsFrontFace;'
    use = 'gl_FrontFacing = stage_input.gl_FrontFacing;'
    if stage == 2 and hlsl.count(decl) == hlsl.count(use) == 1:
        hlsl = hlsl.replace(decl, 'float gl_FrontFacing : VFACE;')
        hlsl = hlsl.replace(use, 'gl_FrontFacing = stage_input.gl_FrontFacing > 0.0f;')
        contract['front_face'] = True
    # D3D9 VPOS has only xy. Adapt only if ALL reads provably use xy.
    decl = 'float4 gl_FragCoord : VPOS;'
    use = 'gl_FragCoord = stage_input.gl_FragCoord + float4(0.5f, 0.5f, 0.0f, 0.0f);'
    if stage == 2 and hlsl.count(decl) == hlsl.count(use) == 1:
        residual = hlsl.replace(decl, '').replace(use, '').replace('static float4 gl_FragCoord;', '')
        if not re.search(r'\bgl_FragCoord\b(?!\.[xy]{1,4}\b)', residual):
            hlsl = hlsl.replace(decl, 'float2 gl_FragCoord : VPOS;')
            hlsl = hlsl.replace(use, 'gl_FragCoord = float4(stage_input.gl_FragCoord + float2(0.5f, 0.5f), 0.0f, 0.0f);')
            contract['vpos_xy_only'] = True
    # Exact tfetch normal unpack sequence from pinned XenosRecomp. Both
    # original branches use a predecoded float4 input supplied by the host.
    # Reject other uses of an integer attribute: blend indices are NOT normals.
    if stage == 1:
        for name in re.findall(r'^static uint4 (in_var_ATTRIB\d+);$', hlsl, re.M):
            packed = packed_expression(name)
            unpacked = 'asfloat('+name+')'
            decl = 'static uint4 '+name+';'
            entry = name+' = stage_input.'+name+';'
            param = re.compile(r'\bfloat4 '+re.escape(name)+r' : TEXCOORD\d+;')
            if (hlsl.count(packed) != 1 or hlsl.count(unpacked) != 1 or
                    hlsl.count(decl) != 1 or hlsl.count(entry) != 1 or
                    len(param.findall(hlsl)) != 1):
                continue
            residue = hlsl.replace(packed, '').replace(unpacked, '').replace(decl, '').replace(entry, '')
            residue = param.sub('', residue)
            if re.search(r'\b'+re.escape(name)+r'\b', residue):
                continue
            hlsl = hlsl.replace(packed, name).replace(unpacked, name).replace(decl, 'static float4 '+name+';')
            contract['predecoded_vertex_inputs'].append({
                'attribute': int(name.removeprefix('in_var_ATTRIB')),
                'source_packed': 'signed_11_11_10', 'source_unpacked': 'float4_bit_pattern',
                'native_type': 'FLOAT4', 'selection': 'original SpecFlags bit 0'})
        # Pinned translator maps ATTRIB9 to BLENDINDICES0. Convert only
        # when its sole use is unsigned-to-float numeric conversion. The
        # host must provide the numerically converted lanes, NOT bitcasts.
        name = 'in_var_ATTRIB9'
        decl = 'static uint4 '+name+';'
        entry = name+' = stage_input.'+name+';'
        param = 'float4 '+name+' : TEXCOORD9;'
        cast = 'float4('+name+')'
        if (hlsl.count(decl)==hlsl.count(entry)==hlsl.count(param)==1 and hlsl.count(cast)>0):
            residue = hlsl.replace(decl,'').replace(entry,'').replace(param,'').replace(cast,'')
            if not re.search(r'\b'+name+r'\b',residue):
                hlsl=hlsl.replace(decl,'static float4 '+name+';').replace(cast,name)
                contract['numeric_vertex_inputs'].append({
                    'attribute':9,'source_semantic':'BLENDINDICES0',
                    'conversion':'uint32_lanes_to_float32_numeric','native_type':'FLOAT4'})
    # Replace only exact single-bit tests. Host supplies a separate numeric
    # 0/1 per bit; arbitrary masks or bit arithmetic remain compiler failures.
    symbols='|'.join(FLAGS)
    tests = re.compile(r'\(('+symbols+r') & (\d+)u\) (==|!=) 0u')
    shifted = re.compile(r'\(\(('+symbols+r') >> (\d+)u\) & 1u\) (==|!=) 0u')
    uniforms = {}
    def flag_name(original, bit, op):
        name = 'HulkSM3_'+FLAGS[original]+'Bit'+str(bit)
        uniforms[name] = {'uniform':name, 'source':original, 'bit':bit, 'values':[0,1]}
        return '('+name+' '+op+' 0.0f)'
    def flag(match):
        original, bits, op = match.groups()
        mask = int(bits)
        if mask <= 0 or mask >= 2**32 or mask & (mask-1):
            return match[0]
        return flag_name(original,mask.bit_length()-1,op)
    def shift_flag(match):
        original, value, op = match.groups()
        bit=int(value)
        return flag_name(original,bit,op) if 0<=bit<32 else match[0]
    hlsl = shifted.sub(shift_flag,tests.sub(flag,hlsl))
    # Some SPIRV-Cross outputs save the masked bit in a local uint before
    # comparing it. Lower only an adjacent declaration/comparison with no
    # other reads of that local, even when duplicated in disjoint scopes.
    temp_pattern=re.compile(r'uint (_\d+) = ('+symbols+r') & (\d+)u;\s*bool (_\d+) = \1 (==|!=) 0u;')
    matches=list(temp_pattern.finditer(hlsl))
    for local in {m[1] for m in matches}:
        group=[m for m in matches if m[1]==local]
        if len(re.findall(r'\b'+local+r'\b',hlsl))!=2*len(group):
            continue
        for m in group:
            mask=int(m[3])
            if 0<mask<2**32 and not mask&(mask-1):
                hlsl=hlsl.replace(m[0],'bool '+m[4]+' = '+flag_name(m[2],mask.bit_length()-1,m[5])+';')
    if uniforms:
        if any(re.search(r'\b'+re.escape(n)+r'\b', hlsl.split('void vert_main()',1)[0].split('void frag_main()',1)[0]) for n in uniforms):
            raise ValueError('host uniform name collision')
        hlsl = ''.join('uniform float '+n+';\n' for n in sorted(uniforms))+hlsl
    contract['host_scalar_flags'] = [uniforms[n] for n in sorted(uniforms)]
    if stage==1:
        hlsl,contract['native_vertex_semantics']=native_vertex_semantics(hlsl)
    if stage==2:
        hlsl=lower_pixel_queries(hlsl,contract,finite_limit)
    return hlsl, contract
