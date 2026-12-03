import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_pixel_control_flow import lower_cube_index, lower_dispatch_switch


class PixelControlFlow(unittest.TestCase):
    def test_cube_index(self):
        src='float3 _86[2] = _61; float4 c=texCUBE(sampler, _86[uint(_455.z)]);'
        out,n=lower_cube_index(src)
        self.assertEqual(n,1)
        self.assertIn('(_455.z < 1.0f ? _86[0] : _86[1])',out)
        for altered in (src.replace('[2]','[3]'),src.replace('texCUBE','tex2D'),src.replace('float3 _86','float4 _86')):
            self.assertEqual(lower_cube_index(altered),(altered,0))
        for i in (0.,0.1,0.999999,1.,1.1,1.999999):
            self.assertEqual(int(i),0 if i<1 else 1)

    def test_dispatch(self):
        src="""for (;;) {
 float x;
 switch (_100) {
 case 0u: { if (a) { _100=1u; continue; } x=1; break; }
 case 1u: { x=2; break; }
 default: { x=3; break; }
 }
 break;
}"""
        out,n=lower_dispatch_switch(src)
        self.assertEqual(n,1)
        self.assertNotIn('switch',out)
        self.assertIn('if (_100 == 0u)',out)
        self.assertIn('else if (_100 == 1u)',out)
        self.assertIn('else { x=3; break; }',out)
        self.assertEqual(out.count('continue;'),1)
        self.assertEqual(src.count('break;'),out.count('break;'))
        for altered in (src.replace('x=2; break;','x=2;'),
                        src.replace('x=2; break;','while(a){break;} break;'),
                        src.replace('case 1u','case 0u'),
                        src.replace(' }\n break;',' }\n x=4;\n break;')):
            self.assertEqual(lower_dispatch_switch(altered),(altered,0))


if __name__=='__main__':unittest.main()
