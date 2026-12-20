import hashlib
import unittest
from unittest.mock import patch as mock_patch

import patch_sdk_native_make_space as make_space


class NativeMakeSpacePatchTests(unittest.TestCase):
    def test_wraps_only_the_pinned_hle_and_is_idempotent(self):
        body = 'HLE_FUNC(D3D_MakeSpace) {\n    return 123;\n}\n'
        source = '// before\n' + body + '// after\n'
        digest = hashlib.sha256(body.encode()).hexdigest()
        with mock_patch.object(make_space, 'BODY_SHA256', digest):
            result = make_space.patch(source)
            self.assertEqual(make_space.patch(result), result)
            self.assertIn('GUEST_ORIG(D3D_MakeSpace)(ctx, base);', result)
            self.assertIn('#else\n' + body + make_space.END, result)
            with self.assertRaises(ValueError):
                make_space.patch(result.replace(make_space.END, ''))
            with self.assertRaises(ValueError):
                make_space.patch(source.replace('123', '456'))


if __name__ == '__main__':
    unittest.main()
