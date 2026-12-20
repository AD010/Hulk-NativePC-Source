import hashlib
import unittest
from unittest.mock import patch as mock_patch

import patch_sdk_native_make_space as make_space


class NativeMakeSpacePatchTests(unittest.TestCase):
    def test_removes_only_the_pinned_legacy_wrapper(self):
        body = 'HLE_FUNC(D3D_MakeSpace) {\n    return 123;\n}\n'
        source = '// before\n' + body + '// after\n'
        digest = hashlib.sha256(body.encode()).hexdigest()
        with mock_patch.object(make_space, 'BODY_SHA256', digest):
            wrapped = source.replace(body, make_space.NATIVE + body + make_space.END)
            self.assertEqual(make_space.unpatch(wrapped), source)
            self.assertEqual(make_space.unpatch(source), source)
            with self.assertRaises(ValueError):
                make_space.unpatch(wrapped.replace(make_space.END, ''))
            with self.assertRaises(ValueError):
                make_space.unpatch(wrapped.replace('123', '456'))


if __name__ == '__main__':
    unittest.main()
