import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_acyclic_dispatch import lower_acyclic_dispatch
from sm3_vertex_bank_texture import lower_bank_texture


class Sm3FinalLimits(unittest.TestCase):
    def test_forward_dispatch(self):
        source="""uint _100 = 0u;
for (;;) {
 float4 _120;
 switch (_100) {
 case 0u: { if (a) { _101=2u; _90=_80; _100=_101; continue; }
            _101=1u; _90=_81; _100=_101; continue; }
 case 1u: { _101=2u; _100=_101; continue; }
 case 2u: { x=1; break; }
 default: { x=2; break; }
 }
 break;
}"""
        text,n=lower_acyclic_dispatch(source)
        self.assertEqual(n,3)
        self.assertNotIn('switch',text)
        self.assertNotIn('for (;;)',text)
        self.assertNotIn('continue;',text)
        self.assertIn('_100 = 65536u; break;',text)
        for bad in (source.replace('_101=2u; _100=_101','_101=0u; _100=_101'),
                    source.replace('_101=2u; _90=_80','_101=3u; _90=_80'),
                    source.replace('float4 _120;','float4 _120=0;'),
                    source.replace('_90=_80;','_101=_80;'),
                    source.replace('uint _100 = 0u;','uint _100 = 1u;')):
            self.assertEqual(lower_acyclic_dispatch(bad),(bad,0))

    def test_vertex_bank(self):
        decl='cbuffer type_HulkVertexConstants : register(b1) { float4 HulkVertexConstants_HulkVertexFloats[256] : packoffset(c0); };'
        source=decl+' float4 v=HulkVertexConstants_HulkVertexFloats[21+min(_64,234)] + HulkVertexConstants_HulkVertexFloats[14];'
        text,n=lower_bank_texture(source)
        self.assertEqual(n,2)
        self.assertIn('register(s3)',text)
        self.assertIn('HulkSM3_ReadVertexConstant(21+min(_64,234))',text)
        self.assertIn('HulkSM3_ReadVertexConstant(14)',text)
        for i in range(256):
            u=(i+0.5)/256
            self.assertEqual(int(u*256),i)
        for bad in (source.replace('[14]','[256]'),source+' sampler2D Other;',
                    source.replace('21+min(_64,234)','++_64'),
                    source.replace('[21+min(_64,234)] +','[21+min(_64,234)] =')):
            self.assertEqual(lower_bank_texture(bad),(bad,0))


if __name__=='__main__':unittest.main()
