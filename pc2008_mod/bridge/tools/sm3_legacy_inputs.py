"""Lower exact SPIRV-Cross SM3 incompatibilities, with an explicit new host ABI.
No guessing of packed uints as floats, implicit zero flags or runtime approval.
"""
import re
import struct

FLAGS = {
    'HulkSharedConstants_g_SwappedTexcoords': 'Swap',
    'HulkSharedConstants_g_SpecFlags': 'Spec',
    'HulkSharedConstants_g_Booleans': 'Bool',
}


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


def lower(hlsl, stage):
    if stage not in (1, 2):
        raise ValueError('invalid stage')
    hlsl = hlsl.replace('\r\n', '\n')
    contract = {'front_face': False, 'vpos_xy_only': False,
                'host_scalar_flags': [], 'predecoded_vertex_inputs': []}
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
    # Replace only exact single-bit tests. Host supplies a separate numeric
    # 0/1 per bit; arbitrary masks or bit arithmetic remain compiler failures.
    tests = re.compile(r'\(('+'|'.join(FLAGS)+r') & (\d+)u\) (==|!=) 0u')
    uniforms = {}
    def flag(match):
        original, bits, op = match.groups()
        mask = int(bits)
        if mask <= 0 or mask >= 2**32 or mask & (mask-1):
            return match[0]
        bit = mask.bit_length()-1
        name = 'HulkSM3_'+FLAGS[original]+'Bit'+str(bit)
        uniforms[name] = {'uniform':name, 'source':original, 'bit':bit, 'values':[0,1]}
        return '('+name+' '+op+' 0.0f)'
    hlsl = tests.sub(flag, hlsl)
    if uniforms:
        if any(re.search(r'\b'+re.escape(n)+r'\b', hlsl.split('void vert_main()',1)[0].split('void frag_main()',1)[0]) for n in uniforms):
            raise ValueError('host uniform name collision')
        hlsl = ''.join('uniform float '+n+';\n' for n in sorted(uniforms))+hlsl
    contract['host_scalar_flags'] = [uniforms[n] for n in sorted(uniforms)]
    return hlsl, contract
