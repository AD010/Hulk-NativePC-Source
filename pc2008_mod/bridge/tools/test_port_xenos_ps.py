import struct
import unittest
import port_xenos_ps as p


def shader(reg=3, creator=b'old', opcode=1):
    version=0xffff0200
    table=bytearray(100)
    struct.pack_into('<7I',table,0,28,76,version,1,28,0,80)
    struct.pack_into('<I4H2I',table,28,64,2,reg,1,0,48,0)
    struct.pack_into('<6HI',table,48,1,3,1,4,1,0,0)
    table[64:69]=b'Tint\0';table[76:76+len(creator)]=creator;table[80:87]=b'ps_2_0\0'
    return struct.pack('<II4s',version,((len(table)//4+1)<<16)|65534,b'CTAB')+table+struct.pack('<4I',0x02000000|opcode,0x800f0000,0xa0e40003,65535)


class PortTest(unittest.TestCase):
    def test_lower(self):
        generated='cbuffer PixelShaderConstants {\nfloat4 Tint : packoffset(c3);\n};\nvoid main(\nin float4 iTex0 : TEXCOORD0,\nout float4 oC0 : SV_Target0\n)\n{\nCubeMapData cubeMapData = (CubeMapData)0;\nfloat4 r0 = iTex0;\noC0 = r0 * Tint;\n}\n'
        result=p.lower(generated,shader())
        self.assertIn('float4 Tint : register(c3);',result)
        self.assertIn('out float4 oC0 : COLOR0',result)
        self.assertNotIn('CubeMapData',result)
        with self.assertRaises(ValueError):p.lower(generated.replace('c3','c4'),shader())
        with self.assertRaises(ValueError):p.lower(generated.replace('r0 * Tint','select(r0,Tint,0)'),shader())
        with self.assertRaises(ValueError):p.lower(generated.replace('SV_Target0','SV_Target1'),shader())
    def test_texture_fetch(self):
        original=bytearray(shader());struct.pack_into('<I4H2I',original,12+28,64,3,2,1,0,48,0)
        struct.pack_into('<6HI',original,12+48,4,12,1,1,1,0,0)
        generated='cbuffer PixelShaderConstants { };\nuint Tint_Texture2DDescriptorIndex : packoffset(c0.z);\nuint Tint_SamplerDescriptorIndex : packoffset(c12.z);\nvoid main(\nin float4 iTex0 : TEXCOORD0,\nout float4 oC0 : SV_Target0\n)\n{\nfloat4 r0 = iTex0;\noC0 = tfetch2D(Tint_Texture2DDescriptorIndex, Tint_SamplerDescriptorIndex, r0.xy, float2(0, 0));\n}\n'
        result=p.lower(generated,original)
        self.assertIn('sampler2D Tint : register(s2);',result)
        self.assertIn('tex2D(Tint, r0.xy)',result)
        with self.assertRaises(ValueError):p.lower(generated.replace('float2(0, 0)','float2(0.5, 0)'),original)
        with self.assertRaises(ValueError):p.lower(generated.replace('c12.z','c12.w'),original)
    def test_normalize(self):
        a=shader(); b=shader(creator=b'new',opcode=2)
        result=p.normalize(a,b)
        self.assertEqual(p.program(result)[1][2],p.program(a)[1][2])
        self.assertEqual(result[-16:],b[-16:])
        with self.assertRaises(ValueError):p.normalize(a,shader(reg=4))
        with self.assertRaises(ValueError):p.normalize(a,b[:-4])
    def test_bad_ctab(self):
        data=bytearray(shader());struct.pack_into('<I',data,12+28+16,1)
        with self.assertRaises(ValueError):p.reflection(p.program(data)[1][2])

if __name__=='__main__':unittest.main()
