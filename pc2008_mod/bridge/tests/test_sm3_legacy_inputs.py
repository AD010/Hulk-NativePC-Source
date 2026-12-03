import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_legacy_inputs import lower, signed_normal, packed_expression, native_vertex_semantics, SIZE_HELPER, F32_MAX_LITERAL


class LegacyInputs(unittest.TestCase):
    def test_face_and_position(self):
        source = """static float4 gl_FragCoord;
static bool gl_FrontFacing;
struct Input {
float4 gl_FragCoord : VPOS;
bool gl_FrontFacing : SV_IsFrontFace;
};
void frag_main() { float a = gl_FragCoord.x; }
void main(Input stage_input) {
gl_FragCoord = stage_input.gl_FragCoord + float4(0.5f, 0.5f, 0.0f, 0.0f);
gl_FrontFacing = stage_input.gl_FrontFacing;
}
"""
        text, contract = lower(source,2)
        self.assertTrue(contract['front_face'] and contract['vpos_xy_only'])
        self.assertIn('float gl_FrontFacing : VFACE;',text)
        self.assertIn('stage_input.gl_FrontFacing > 0.0f',text)
        self.assertIn('float2 gl_FragCoord : VPOS;',text)
        for bad in ('gl_FragCoord.z','gl_FragCoord.xz','gl_FragCoord'):
            text, contract = lower(source.replace('gl_FragCoord.x',bad),2)
            self.assertFalse(contract['vpos_xy_only'])
            self.assertIn('float4 gl_FragCoord : VPOS;',text)

    def test_flags(self):
        text, contract = lower('void vert_main() { if ((HulkSharedConstants_g_Booleans & 2147483648u) != 0u) {} if ((HulkSharedConstants_g_SpecFlags & 3u) == 0u) {} }',1)
        self.assertIn('uniform float HulkSM3_BoolBit31;',text)
        self.assertIn('(HulkSM3_BoolBit31 != 0.0f)',text)
        self.assertIn('& 3u',text)
        self.assertEqual(contract['host_scalar_flags'][0]['bit'],31)

    def test_normal(self):
        n = 'in_var_ATTRIB2'
        source = ('static uint4 '+n+';\nstruct Input { float4 '+n+' : TEXCOORD2; };\n'
                  'void vert_main() { if (flag) { decoded = '+packed_expression(n)+'; } else { decoded = asfloat('+n+'); }}\n'
                  'void main(Input stage_input) { '+n+' = stage_input.'+n+'; }')
        text, contract=lower(source,1)
        self.assertEqual(len(contract['predecoded_vertex_inputs']),1)
        self.assertIn('static float4 '+n,text)
        self.assertEqual(text.count('decoded = '+n+';'),2)
        for altered in (source+' void other() { uint v = '+n+'.x; }',source.replace('1023u','1022u',1)):
            text, contract=lower(altered,1)
            self.assertEqual(text,altered)
            self.assertFalse(contract['predecoded_vertex_inputs'])

    def test_signed_normal_boundaries(self):
        self.assertEqual(signed_normal(0),(0,0,0,0))
        self.assertEqual(signed_normal(0xffffffff),(-1/1024,-1/1024,-1/512,0))
        self.assertEqual(signed_normal(1024|(1024<<11)|(512<<22)),(-1,-1,-1,0))
        self.assertEqual(signed_normal(1023|(1023<<11)|(511<<22)),(1023/1024,1023/1024,511/512,0))
        for value in (-1,2**32,True):
            with self.assertRaises(ValueError): signed_normal(value)


    def test_shifted_bit(self):
        src='void vert_main() { if (((HulkSharedConstants_g_SwappedTexcoords >> 2u) & 1u) != 0u) {} }'
        text, contract=lower(src,1)
        self.assertIn('HulkSM3_SwapBit2 != 0.0f',text)
        self.assertEqual(contract['host_scalar_flags'][0]['bit'],2)
        self.assertEqual(lower(src.replace('2u','32u'),1)[0],src.replace('2u','32u'))

    def test_numeric_blend_indices(self):
        src=('static uint4 in_var_ATTRIB9;\nstruct Input { float4 in_var_ATTRIB9 : TEXCOORD9; };\n'
             'void vert_main() { float4 b = float4(in_var_ATTRIB9) * 4.0f; }\n'
             'void main(Input stage_input) { in_var_ATTRIB9 = stage_input.in_var_ATTRIB9; }')
        text,contract=lower(src,1)
        self.assertIn('static float4 in_var_ATTRIB9;',text)
        self.assertIn('float4 b = in_var_ATTRIB9 * 4.0f;',text)
        self.assertEqual(contract['numeric_vertex_inputs'][0]['source_semantic'],'BLENDINDICES0')
        bad=src+' void other(){ uint x=in_var_ATTRIB9.x; }'
        self.assertEqual(lower(bad,1)[0],bad)


    def test_native_vertex_semantics(self):
        src=('struct SPIRV_Cross_Input { float4 in_var_ATTRIB0 : TEXCOORD0; '
             'float4 in_var_ATTRIB4 : TEXCOORD4; float4 in_var_ATTRIB9 : TEXCOORD9; '
             'float4 in_var_ATTRIB15 : TEXCOORD15; }; '
             'struct SPIRV_Cross_Output { float4 out_var_TEXCOORD0 : TEXCOORD0; };')
        text,rows=native_vertex_semantics(src)
        self.assertIn('in_var_ATTRIB0 : POSITION0;',text)
        self.assertIn('in_var_ATTRIB4 : TEXCOORD0;',text)
        self.assertIn('in_var_ATTRIB9 : BLENDINDICES0;',text)
        self.assertIn('in_var_ATTRIB15 : TEXCOORD15;',text)
        self.assertIn('out_var_TEXCOORD0 : TEXCOORD0;',text)
        self.assertTrue(rows[-1]['requires_original_declaration_witness'])
        with self.assertRaises(ValueError):
            native_vertex_semantics(src.replace('in_var_ATTRIB4 : TEXCOORD4','in_var_ATTRIB4 : TEXCOORD5'))


    def test_mip_zero_query(self):
        src=SIZE_HELPER+'\nvoid frag_main(){ uint _12_dummy_parameter; float2 d=float2(spvTextureSize(HulkTexture2D_s1, uint(0), _12_dummy_parameter)); }'
        text,c=lower(src,2)
        self.assertNotIn('spvTextureSize',text)
        self.assertIn('float2 d=HulkSM3_TextureSize1;',text)
        self.assertEqual(c['texture_dimensions'][0]['mip'],0)
        for bad in (src.replace('uint(0)','uint(1)'),src.replace(' }',' uint m=_12_dummy_parameter; }')):
            text,c=lower(bad,2)
            self.assertEqual(text,bad)
            self.assertFalse(c['texture_dimensions'])

    def test_exact_finite_limit_retry(self):
        src='void frag_main(){ float x=clamp(0.0f,-'+F32_MAX_LITERAL+','+F32_MAX_LITERAL+'); }'
        self.assertEqual(lower(src,2)[0],src)
        text,c=lower(src,2,finite_limit=True)
        self.assertEqual(c['float_max_bits'],'0x7f7fffff')
        self.assertIn('-HulkSM3_FloatMax,HulkSM3_FloatMax',text)

    def test_local_bit_test(self):
        src='void frag_main(){ uint _466 = HulkSharedConstants_g_Booleans & 65536u; bool _467 = _466 != 0u; }'
        text,c=lower(src,2)
        self.assertIn('bool _467 = (HulkSM3_BoolBit16 != 0.0f);',text)
        self.assertEqual(c['host_scalar_flags'][0]['bit'],16)
        bad=src.replace(' }',' uint other = _466; }')
        self.assertEqual(lower(bad,2)[0],bad)


if __name__=='__main__': unittest.main()
