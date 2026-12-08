#!/usr/bin/env python3
"""Synthetic compiler-protocol tests. Never require original Hulk shader bytes."""
import hashlib
import json
import os
import sys
from pathlib import Path
import struct
import tempfile
import unittest
from hulk_xenos_to_spirv import spirv_info, encode_bank, manifest_entries, compile_private_bank, ADAPTER_MARKER, GRADIENT_ADAPTER_MARKER


def fake_spv(stage):
    words = [0x07230203, 0x00010500, 0, 12, 0,
             0x00020011, 1, 0x0003000e, 0, 1,
             0x0005000f, 0 if stage == 'VS' else 4, 1, 0x6e69616d, 0]
    return struct.pack('<' + 'I' * len(words), *words)


class OfflineShaderTests(unittest.TestCase):
    def test_zero_texel_offset_keeps_exact_nonzero_arithmetic(self):
        from hulk_eor_vulkan_hlsl import specialize_zero_texel_offset
        source = ('return texture.Sample(sampler, texCoord + offset / '
                  'getTexture2DDimensions(texture));')
        result = specialize_zero_texel_offset(source)
        self.assertIn('any(offset != 0.0)', result)
        self.assertIn('offset / getTexture2DDimensions(texture)', result)
        self.assertIn('float2(0.0, 0.0)', result)
        self.assertEqual(specialize_zero_texel_offset(result), result)
        weights = 'frac(texCoord * getTexture2DDimensions(texture) + offset - 0.5)'
        self.assertEqual(specialize_zero_texel_offset(weights), weights)

    def test_resolve_level_zero_uses_per_stage_slot_extent(self):
        from hulk_eor_vulkan_hlsl import lower_resolve_level_zero, native_resources
        body = ('tfetch2DLevelZero(HulkTexture2D_s3, HulkSampler_s3, uv, float2(1,-2)); '
                'tfetch2DLevelZero ( HulkTexture2D_s7, HulkSampler_s7, uv, float2(0,0)); '
                'tfetch2D(HulkTexture2D_s3, HulkSampler_s3, uv, offset);')
        for stage, name, binding in (('VS', 'HulkVertexResolveExtents', 3),
                                      ('PS', 'HulkPixelResolveExtents', 4)):
            lowered, decl = lower_resolve_level_zero(body, stage)
            self.assertIn('HulkResolveLevelZero(3u, HulkTexture2D_s3,', lowered)
            self.assertIn('HulkResolveLevelZero(7u, HulkTexture2D_s7,', lowered)
            self.assertIn('tfetch2D(HulkTexture2D_s3,', lowered)
            self.assertIn(f'{name} : register(b{binding}, space2)', decl[0])
            self.assertIn('HulkResolveExtents[slot].xy', decl[1])
            self.assertIn('image.GetDimensions(w,h)', decl[1])
            self.assertIn('uv += offset / extent', decl[1])
            self.assertIn('image.SampleLevel(state, uv, 0.0)', decl[1])
            self.assertEqual(lower_resolve_level_zero(lowered, stage), (lowered, []))
        source = (
            'Texture2D<float4> g_Texture2DDescriptorHeap[] : register(t0, space0);\n'
            'SamplerState g_SamplerDescriptorHeap[] : register(s0, space0);\n'
            '#define Tex_Texture2DDescriptorIndex vk::RawBufferLoad<uint>(g_PushConstants.SharedConstants + 12)\n'
            '#define Tex_SamplerDescriptorIndex vk::RawBufferLoad<uint>(g_PushConstants.SharedConstants + 204)\n'
            'struct PushConstants { uint placeholder; };\n'
            '#define g_SpecConstants() g_SpecConstants\n'
            'void main() { float4 c = tfetch2DLevelZero(Tex_Texture2DDescriptorIndex, '
            'Tex_SamplerDescriptorIndex, float2(0,0), float2(1,1)); }')
        lowered = native_resources(source, 'PS')
        self.assertIn('HulkPixelResolveExtents : register(b4, space2)', lowered)
        self.assertIn('HulkResolveLevelZero(3u, HulkTexture2D_s3, HulkSampler_s3,', lowered)
        self.assertNotIn('DescriptorIndex', lowered)
        ordinary = native_resources(source.replace('tfetch2DLevelZero(', 'tfetch2D('), 'PS')
        self.assertNotIn('HulkPixelResolveExtents', ordinary)

    def test_relative_float_reads_guard_signed_final_address(self):
        from hulk_eor_vulkan_hlsl import native_resources
        for stage, shader, base, count in (
                ('VS', 'Vertex', 0, 256), ('PS', 'Pixel', 12, 212),
                ('VS', 'Vertex', 255, 1), ('PS', 'Pixel', 223, 1)):
            with self.subTest(stage=stage, base=base):
                bank = 'Hulk' + shader + 'Floats'
                source = (
                    'Texture2D<float4> g_Texture2DDescriptorHeap[] : register(t0, space0);\n'
                    'struct PushConstants { uint placeholder; };\n'
                    '#define g_SpecConstants() g_SpecConstants\n'
                    f'#define C(INDEX) select((INDEX) < {count}, '
                    f'vk::RawBufferLoad<float4>(g_PushConstants.{shader}ShaderConstants + '
                    f'({base} + min(INDEX, {count-1})) * 16, 0x10), 0.0)\n'
                    'void main() { float4 c = C(-1); }\n')
                result = native_resources(source, stage)
                self.assertIn(f'{bank}[256]', result)
                self.assertIn(f'#define C(INDEX) {bank}ReadRelative({base}, int(INDEX), {count})', result)
                self.assertIn('clamp(relativeIndex, -base, count - 1)', result)
                self.assertIn(f'{bank}[base + safeIndex]', result)
                self.assertIn('relativeIndex == safeIndex ? value : float4(0.0, 0.0, 0.0, 0.0)', result)
                self.assertNotIn('RawBufferLoad', result)
                for i in (-2**31, -base-1, -base, 0, count-1, count, 2**31-1):
                    safe = max(-base, min(i, count-1))
                    self.assertTrue(0 <= base + safe < 256)
                    self.assertEqual(i == safe, 0 <= base + i < 256 and i < count)
                for invalid in (
                    source.replace(f'< {count},', '< 0,'),
                    source.replace(f'min(INDEX, {count-1})', f'min(INDEX, {count})'),
                ):
                    with self.assertRaises(ValueError):
                        native_resources(invalid, stage)

    def test_structural_stage(self):
        self.assertEqual(spirv_info(fake_spv('VS'), 'VS'), 15)
        self.assertEqual(spirv_info(fake_spv('PS'), 'PS'), 15)
        with self.assertRaises(ValueError): spirv_info(fake_spv('VS'), 'PS')
        with self.assertRaises(ValueError): spirv_info(fake_spv('VS')[:-4], 'VS')
        with self.assertRaises(ValueError): spirv_info(b'', 'VS')
        with self.assertRaises(ValueError): spirv_info(fake_spv('VS') + b'\0', 'VS')

    def test_aot_entrypoint_matches_native_vulkan_loader(self):
        # No private game binaries: negative cases that were previously
        # accepted by offline DXC AOT and later refused by ShaderBank::Load.
        words = list(struct.unpack('<15I', fake_spv('VS')))
        duplicated = words + words[10:15]
        with self.assertRaises(ValueError):
            spirv_info(struct.pack('<' + 'I'*len(duplicated), *duplicated), 'VS')
        wrong_padding = words.copy()
        wrong_padding[14] = 0x12340000  # main NUL followed by hidden bytes
        with self.assertRaises(ValueError):
            spirv_info(struct.pack('<15I', *wrong_padding), 'VS')
        wrong_interface = words.copy()
        wrong_interface[10] = 0x0006000f
        wrong_interface.append(0)  # invalid SPIR-V interface ID
        with self.assertRaises(ValueError):
            spirv_info(struct.pack('<16I', *wrong_interface), 'VS')
        with_interface = words.copy()
        with_interface[10] = 0x0006000f
        with_interface.append(2)  # valid in-bound interface variable ID
        self.assertEqual(spirv_info(struct.pack('<16I', *with_interface), 'VS'), 16)

    def test_bank_layout_and_reject_duplicate(self):
        vs = ('ab' * 32, 'VS', fake_spv('VS'))
        ps = ('cd' * 32, 'PS', fake_spv('PS'))
        packed = encode_bank([vs, ps])
        self.assertEqual(packed[:8], b'HEORSPV1')
        self.assertEqual(struct.unpack_from('<II', packed, 8), (2, 2))
        self.assertEqual(packed[16:48], bytes.fromhex(vs[0]))
        self.assertEqual(struct.unpack_from('<II', packed, 48), (1, 15))
        with self.assertRaises(ValueError): encode_bank([vs, vs])
        with self.assertRaises(ValueError): encode_bank([('ab' * 32, 'PS', fake_spv('VS'))])

    def test_private_sources_and_atomic_full_coverage(self):
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            root = folder / 'private'
            (root / 'Xenos').mkdir(parents=True)
            entries = []
            for stage, value in [('VS', b'A' * 48), ('PS', b'B' * 48)]:
                digest = hashlib.sha256(value).hexdigest()
                (root / 'Xenos' / (digest + '.xenos.bin')).write_bytes(value)
                entries.append({'sha256': digest, 'stage': stage, 'bytes': 48})
            manifest = {'bank_version': 1, 'platform': 'Xbox360',
                        'shader_containers': entries}
            manifest_path = root / 'manifest.json'
            manifest_path.write_text(json.dumps(manifest))
            script = folder / 'fake_tool.py'
            script.write_text('''#!/usr/bin/env python3
import pathlib,sys,struct
args=sys.argv[1:]
if '-Fo' in args:
    pathlib.Path(__file__).with_suffix('.dxc_args').write_text(' '.join(args))
    stage='VS' if 'vs_6_0' in args else 'PS'
    words=[0x07230203,0x10500,0,12,0,0x20011,1,0x3000e,0,1,0x5000f,
           0 if stage=='VS' else 4,1,0x6e69616d,0]
    pathlib.Path(args[args.index('-Fo')+1]).write_bytes(struct.pack('<15I',*words))
elif '--target-env' not in args:
    pathlib.Path(args[1]).write_text('// HULK_EOR_XENOSRECOMP_STRICT_LOD2D_V1\\n// HULK_EOR_XENOSRECOMP_GRAD2D_V1\\nvoid main() {}')
''')
            script.chmod(0o755)
            if os.name == 'nt':
                # Windows CreateProcess cannot execute a Python source file as
                # a native executable. Exercise the same subprocess protocol.
                wrapper = folder / 'fake_tool.cmd'
                wrapper.write_text('@echo off\r\n"' + sys.executable +
                                   '" "' + str(script) + '" %*\r\n')
                script = wrapper
            header = folder / 'shader_common.h'
            header.write_text('// synthetic')
            output = root / 'native.spvbank'
            result = compile_private_bank(manifest_path, output,
                                          xenosrecomp=script, dxc=script,
                                          spirv_val=script, shader_common=header,
                                          repo_root=folder / 'public')
            self.assertEqual(result['source_shaders'], 2)
            self.assertEqual(result['compiled'], 2)
            flags = (folder / 'fake_tool.dxc_args').read_text()
            self.assertIn('-fspv-reflect', flags)
            self.assertNotIn('-Qstrip_debug', flags)
            self.assertFalse(result['runtime_material_binding_verified'])
            self.assertEqual(ADAPTER_MARKER, 'HULK_EOR_XENOSRECOMP_STRICT_LOD2D_V1')
            self.assertEqual(GRADIENT_ADAPTER_MARKER, 'HULK_EOR_XENOSRECOMP_GRAD2D_V1')
            saved = output.read_bytes()
            self.assertEqual(saved[:8], b'HEORSPV1')
            (root / 'Xenos' / (entries[1]['sha256'] + '.xenos.bin')).write_bytes(b'X' * 48)
            with self.assertRaises(ValueError):
                compile_private_bank(manifest_path, output,
                                     xenosrecomp=script, dxc=script, spirv_val=script,
                                     shader_common=header, repo_root=folder / 'public')
            self.assertEqual(output.read_bytes(), saved)
            with self.assertRaises(ValueError): manifest_entries({}, root)
            with self.assertRaises(ValueError):
                compile_private_bank(manifest_path, folder / 'public' / 'bank',
                                     xenosrecomp=script, dxc=script, spirv_val=script,
                                     shader_common=header, repo_root=folder / 'public')


if __name__ == '__main__':
    unittest.main()
