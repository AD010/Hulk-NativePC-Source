import hashlib
import unittest
from unittest.mock import patch as mock_patch

import patch_sdk_native_tiling as tiling


class NativeTilingPatchTests(unittest.TestCase):
    def test_boundaries_precede_original_and_patch_is_idempotent(self):
        bodies = {name: f"HLE_FUNC({name}) {{\n    return 123;\n}}\n" for name in tiling.NAMES}
        hashes = {name: hashlib.sha256(body.encode()).hexdigest() for name, body in bodies.items()}
        with mock_patch.object(tiling, 'BODY_HASHES', hashes):
            result = tiling.patch('\n'.join(bodies.values()))
            self.assertEqual(tiling.patch(result), result)
            for name, constant in tiling.NAMES.items():
                wrapper = tiling.native_wrapper(name)
                self.assertLess(wrapper.index(constant), wrapper.index(f'GUEST_ORIG({name})(ctx, base)'))
                self.assertIn(wrapper + bodies[name] + tiling.END, result)
            with self.assertRaises(ValueError):
                tiling.patch(result.replace('return 123;', 'return 456;', 1))


if __name__ == '__main__':
    unittest.main()
