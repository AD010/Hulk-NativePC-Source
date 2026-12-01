#!/usr/bin/env python3
"""Offline XenosRecomp -> legacy D3D9 pixel shader adapter (bounded subset).
Private input/output only. Same effect/technique must be independently verified.
Unsupported constructs fail closed; never claim shader or material parity.
"""
import argparse
import hashlib
import math
import re
import struct
import subprocess
import tempfile
from pathlib import Path


def require(ok, message):
    if not ok:
        raise ValueError(message)


def program(data):
    require(12 <= len(data) <= 524288 and len(data) % 4 == 0, 'invalid shader size')
    w = struct.unpack('<%dI' % (len(data)//4), data)
    require(w[0] in (0xffff0200, 0xffff0300), 'expected PC ps_2_0 or ps_3_0')
    at = 1; table = None; decl = []
    while at < len(w):
        token = w[at]; op = token & 65535
        if op == 65535:
            require(token == 65535 and at == len(w)-1 and table is not None, 'invalid END/CTAB')
            return w[0], table, tuple(decl)
        if op == 65534:
            n = (token >> 16) & 32767
            require(n and at+1+n <= len(w), 'invalid comment')
            if w[at+1] == 0x42415443:
                require(table is None and n >= 8, 'invalid CTAB')
                table = (at*4, (at+1+n)*4, data[(at+2)*4:(at+1+n)*4])
        else:
            n = (token >> 24) & 15
            require(not token & 0x80000000 and at+1+n <= len(w), 'invalid instruction')
            if op == 31:
                require(n == 2, 'invalid DCL')
                decl.append(w[at:at+3])
        at += 1+n
    raise ValueError('missing END')


def reflection(table, endian='<'):
    def read(fmt, at):
        require(0 <= at <= len(table)-struct.calcsize(fmt), 'CTAB field out of bounds')
        return struct.unpack_from(endian+fmt[1:], table, at)
    size, creator, version, count, offset, flags, target = read('<7I', 0)
    require(size == 28 and count <= 256 and offset >= 28, 'unsupported CTAB header')
    def name(at):
        require(0 < at < len(table), 'CTAB string out of bounds')
        end = table.find(b'\0', at)
        require(end > at, 'unterminated CTAB string')
        return table[at:end].decode('ascii')
    result = {}; occupied = set()
    for i in range(count):
        no, rs, reg, slots, reserved, ty, default = read('<I4H2I', offset+20*i)
        symbol = name(no)
        shape = read('<6HI', ty)
        # Leaf float scalars/vectors and 2D samplers only. The original PC
        # CTAB and defaults are restored after validated compilation.
        float_leaf=(shape==(0,3,1,1,1,0,0) or
                    shape in ((1,3,1,2,1,0,0),(1,3,1,3,1,0,0),(1,3,1,4,1,0,0)))
        if default:
            require(rs == 2 and default >= 28 and default % 4 == 0,
                    'unsupported CTAB default')
            require(float_leaf,'unsupported default float layout')
            # D3D9 CTAB default data occupies its full float register. Keep
            # the existing packed-source allowance for Xenos CTAB only.
            read('<%df' % (4 if endian=='<' else shape[3]),default)
        require(not reserved and slots == 1 and
                (rs == 2 and float_leaf and reg < 224 or
                 rs == 3 and shape == (4,12,1,1,1,0,0) and reg < 16),
                'unsupported CTAB constant layout: '+symbol)
        require(re.fullmatch(r'[A-Za-z_]\w*', symbol, re.ASCII) and
                symbol not in result and (rs,reg) not in occupied, 'ambiguous CTAB binding')
        result[symbol] = (rs,reg,shape)
        occupied.add((rs,reg))
    return version, result


def xenos_reflection(data):
    require(36 <= len(data) <= 8<<20, 'invalid Xenos container size')
    flags, virtual, physical, _, ct, defs, shader, z1, z2 = struct.unpack_from('>9I', data)
    require(flags == 0x102a1100 and virtual >= 36 and physical > 0 and
            virtual+physical == len(data) and 36 <= ct <= virtual-4 and
            36 <= shader < virtual and (not defs or 36 <= defs < virtual) and not z1 and not z2,
            'invalid Xenos pixel shader envelope')
    size = struct.unpack_from('>I', data, ct)[0]
    require(28 <= size <= virtual-ct-4, 'invalid Xenos CTAB extent')
    _, bindings = reflection(data[ct+4:ct+4+size], '>')
    return bindings


def lower(generated, original, xbox=None, *, target_profile=None):
    version, table, _ = program(original)
    rv, bindings = reflection(table[2])
    require(rv == version, 'CTAB shader version mismatch')
    require(target_profile in (None, 'ps_2_0', 'ps_3_0'), 'unsupported D3D9 target profile')
    target = target_profile or ('ps_2_0' if version == 0xffff0200 else 'ps_3_0')
    source_bindings = bindings if xbox is None else xenos_reflection(xbox)
    require(set(source_bindings)==set(bindings) and all(
        (rs,shape)==(source_bindings[name][0],source_bindings[name][2])
        for name,(rs,_,shape) in bindings.items()), 'PC/Xbox named constant types differ')
    prefix, sep, tail = generated.partition('void main(')
    require(sep and 'cbuffer PixelShaderConstants' in prefix, 'unknown XenosRecomp PS dialect')
    signature, sep, body = tail.partition(')\n{')
    require(sep and body.rstrip().endswith('}'), 'unknown entry shape')
    body = body.rstrip()[:-1]
    # Only a single color output, original interpolator semantics, no position/face.
    outputs = re.findall(r'out\s+float4\s+(\w+)\s*:\s*SV_Target(\d+)', signature)
    require(outputs == [('oC0','0')] and len(re.findall(r'\bout\b',signature)) == 1,
            'unsupported pixel outputs')
    params=[]
    for symbol, semantic in re.findall(r'in\s+float4\s+(\w+)\s*:\s*(\w+)', signature):
        if re.search(r'\b'+re.escape(symbol)+r'\b', body):
            require(re.fullmatch(r'(?:TEXCOORD|COLOR)\d+',semantic), 'unsupported interpolator: '+semantic)
            params.append('in float4 '+symbol+' : '+semantic)
    body = re.sub(r'\bCubeMapData\s+cubeMapData\s*=\s*\(CubeMapData\)0\s*;', '', body)
    constants = dict(re.findall(r'\bfloat4\s+(\w+)\s*:\s*packoffset\(c(\d+)\);',prefix))
    descriptors = {(name,kind):int(slot)*4+'xyzw'.index(component) for name,kind,slot,component in
                   re.findall(r'\buint\s+(\w+)_(Texture2D|Sampler)DescriptorIndex\s*:\s*packoffset\(c(\d+)\.([xyzw])\);',prefix)}
    declarations=[]
    for name,(rs,reg,shape) in sorted(bindings.items()):
        source_reg=source_bindings[name][1]
        if rs == 2:
            require(constants.get(name) == str(source_reg), 'unmatched Xbox float register: '+name)
            require(reg < (32 if target == 'ps_2_0' else 224), 'PC float register limit')
            cols=shape[3]
            if cols<4:
                # XenosRecomp exposes a float4 register; the native PC
                # CTAB may expose fewer components. Refuse any read of a
                # component the original engine does not bind. Scalars
                # need explicit splat lowering to avoid relying on FXC
                # accepting a swizzle on a scalar expression.
                uses=list(re.finditer(r'\b'+re.escape(name)+r'\b',body))
                allowed='xyzw'[:cols]+'rgba'[:cols]
                for use in uses:
                    swizzle=re.match(r'\.([xyzwrgba]{1,4})\b',body[use.end():])
                    require(swizzle and all(c in allowed for c in swizzle[1]),
                            'unbound component: '+name)
                    require(all(c in 'xyzw' for c in swizzle[1]) or
                            all(c in 'rgba' for c in swizzle[1]),'mixed swizzle components')
                if cols==1:
                    def scalar_swizzle(m):
                        count=len(m[1])
                        return name if count==1 else 'float'+str(count)+'('+', '.join([name]*count)+')'
                    body=re.sub(r'\b'+re.escape(name)+r'\.([xr]{1,4})\b',scalar_swizzle,body)
            typename='float' if cols==1 else 'float'+str(cols)
            declarations.append(f'{typename} {name} : register(c{reg});')
        else:
            require(descriptors.get((name,'Texture2D')) == source_reg and
                    descriptors.get((name,'Sampler')) == source_reg+48, 'unmatched Xbox sampler: '+name)
            declarations.append(f'sampler2D {name} : register(s{reg});')
    def fetch(m):
        name, uv = m.groups()
        require(name in bindings and bindings[name][0] == 3, 'unmatched texture fetch')
        return f'tex2D({name}, {uv})'
    body = re.sub(r'\btfetch2D\(\s*(\w+)_Texture2DDescriptorIndex\s*,\s*\1_SamplerDescriptorIndex\s*,\s*(\w+(?:\.[xyzw]{2})?)\s*,\s*float2\(\s*0(?:\.0+)?\s*,\s*0(?:\.0+)?\s*\)\s*\)',fetch,body)
    def literal(m):
        vals=[struct.unpack('<f',struct.pack('<I',int(v,16)))[0] for v in m.groups()]
        require(all(math.isfinite(v) for v in vals), 'nonfinite source literal')
        return 'float4('+', '.join(repr(v) for v in vals)+')'
    body=re.sub(r'asfloat\(uint4\(\s*(0x[0-9A-Fa-f]{1,8})\s*,\s*(0x[0-9A-Fa-f]{1,8})\s*,\s*(0x[0-9A-Fa-f]{1,8})\s*,\s*(0x[0-9A-Fa-f]{1,8})\s*\)\)',literal,body)
    require(not re.search(r'\b(?:iPos|iFace|cubeMapData|CubeMapData|uint\w*|asfloat|asuint|select|switch|while|for|discard|clip|g_\w*|tfetch\w*|getWeights\w*|getPixelCoord|\w*DescriptorIndex)\b|vk::|#|\[\[',body), 'unsupported Xenos operation or state')
    params.append('out float4 oC0 : COLOR0')
    return '\n'.join(declarations)+'\nvoid main('+', '.join(params)+')\n{'+body+'}\n'


def normalize(original, compiled):
    v,a,d = program(original); V,b,D = program(compiled)
    require(v == V and d == D and reflection(a[2]) == reflection(b[2]),
            'compiled PC register/interpolator contract differs')
    # Retain original metadata exactly (the existing runtime gate checks it).
    result=compiled[:b[0]]+original[a[0]:a[1]]+compiled[b[1]:]
    require(program(result)[1][2] == a[2], 'CTAB normalization failed')
    return result


def compile_shader(fxc, generated, original, xbox, *, probe_sm3=False):
    version,_,_=program(original)
    profile='ps_3_0' if probe_sm3 else ('ps_2_0' if version==0xffff0200 else 'ps_3_0')
    source=lower(generated,original,xbox,target_profile=profile)
    with tempfile.TemporaryDirectory(prefix='hulk_d3d9_') as folder:
        src=Path(folder)/'port.hlsl'; dst=Path(folder)/'port.bin'
        src.write_text(source,encoding='utf-8')
        subprocess.run([str(fxc.resolve()),'/nologo','/T',profile,'/E','main','/Fo',str(dst),str(src)],check=True,timeout=120)
        compiled=dst.read_bytes()
    if probe_sm3:
        # An SM3 candidate cannot inherit an SM2 CTAB or DCL ABI. Never
        # install it as a runtime override without verified VS/PS pairing.
        v,ctab,_=program(compiled)
        require(v==0xffff0300 and reflection(ctab[2])[0]==v,'compiler returned wrong SM3 profile')
        require(reflection(program(original)[1][2])[1]==reflection(ctab[2])[1],
                'SM3 candidate changed constant ABI')
        return compiled
    return normalize(original,compiled)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pc-bin',type=Path,required=True)
    p.add_argument('--xbox-bin',type=Path,required=True,help='verified matching original Xenos pixel container')
    p.add_argument('--generated-hlsl',type=Path,required=True,help='private output of XenosRecomp for the verified matching PS')
    p.add_argument('--fxc',type=Path,required=True)
    p.add_argument('--out',type=Path,required=True,help='private HulkBridge/shaders directory')
    p.add_argument('--probe-sm3',action='store_true',help='compile SM3 candidate for inspection only, never install it')
    a=p.parse_args()
    repo=Path(__file__).resolve().parents[3]; out=a.out.resolve()
    require(out!=repo and repo not in out.parents,'shader cache must stay outside source repository')
    original=a.pc_bin.read_bytes()
    generated=a.generated_hlsl.read_text(encoding='utf-8')
    compiled=compile_shader(a.fxc,generated,original,a.xbox_bin.read_bytes(),probe_sm3=a.probe_sm3)
    # Deliberately distinct directory AND file suffix from the ASI lookup.
    if a.probe_sm3:
        out=out/'sm3_research'
    out.mkdir(parents=True,exist_ok=True)
    name=('SM3_CANDIDATE_' if a.probe_sm3 else 'PS_')+hashlib.sha256(original).hexdigest()+('.ps30' if a.probe_sm3 else '.bin')
    with (out/name).open('xb') as f:f.write(compiled)
    print('Compiled cache candidate:',name,'(requires Windows game validation)')

if __name__=='__main__':main()
