import math
import unittest

from experiment_hulk_gamma_ps import floor_scaled_variant, zero_phase_variant

ASSEMBLY = """; SPIR-V
; Bound: 124
%1 = OpExtInstImport "GLSL.std.450"
%22 = OpTypeFloat 32
%24 = OpTypeVector %22 2
%25 = OpConstantComposite %24 %23 %23
%34 = OpConstantComposite %24 %27 %27
%2 = OpFunction %47 None %48
%68 = OpFSub %24 %67 %25
%69 = OpSelect %22 %66 %26 %53
%70 = OpCompositeConstruct %24 %69 %26
%71 = OpFMul %24 %68 %70
%2 = OpFunctionEnd
"""


class GammaSpirvExperimentTests(unittest.TestCase):
    def test_floor_variant_inserts_scale_before_frontface(self):
        result = floor_scaled_variant(ASSEMBLY, 2.0, 2.5)
        self.assertIn("%124 = OpConstant %22 0.5", result)
        self.assertIn("%125 = OpConstant %22 0.4", result)
        self.assertIn("%127 = OpFMul %24 %68 %126", result)
        self.assertIn("%128 = OpExtInst %24 %1 Floor %127", result)
        self.assertIn("%71 = OpFMul %24 %128 %70", result)
        self.assertLess(result.index("OpExtInst %24 %1 Floor"), result.index("%69 = OpSelect"))

    def test_zero_phase_variant_only_replaces_position_phase(self):
        result = zero_phase_variant(ASSEMBLY)
        self.assertIn("%68 = OpCopyObject %24 %34", result)
        self.assertIn("%71 = OpFMul %24 %68 %70", result)
        self.assertEqual(result.count("OpCopyObject %24 %34"), 1)

    def test_invalid_scale_is_rejected(self):
        for x, y in ((0.0, 1.0), (1.0, 0.5), (math.nan, 2.0), (1.0, math.inf)):
            with self.subTest(x=x, y=y):
                with self.assertRaises(ValueError):
                    floor_scaled_variant(ASSEMBLY, x, y)

    def test_unrecognized_shader_layout_is_rejected(self):
        with self.assertRaises(ValueError):
            floor_scaled_variant(ASSEMBLY.replace("%68 = OpFSub", "%68 = OpFAdd"), 1.5, 1.5)
        with self.assertRaises(ValueError):
            zero_phase_variant(ASSEMBLY.replace("%68 = OpFSub", "%68 = OpFAdd"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
