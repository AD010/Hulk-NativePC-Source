import unittest

from patch_sdk_prebuilt_runtime import patch_source


class PrebuiltRuntimePatchTests(unittest.TestCase):
    def setUp(self):
        self.source = (
            "namespace app {\n"
            "bool PrepareGameCode(const GameFiles& game) {\n"
            "    return BuildWithWindow(game);\n"
            "}\n\n"
            "}  // namespace app\n"
        )

    def test_wraps_original_and_adds_strict_prebuilt_path(self):
        patched = patch_source(self.source)
        self.assertIn("#ifdef HULK_PREBUILT_GAME_CODE_ONLY", patched)
        self.assertIn("Sha1(game.xex) != kImageSha1", patched)
        self.assertIn("dispatch::Load(dll)", patched)
        self.assertIn("first-launch compilation is disabled", patched)
        self.assertIn("#else\nbool PrepareGameCode(const GameFiles& game)", patched)
        self.assertIn("return BuildWithWindow(game);", patched)
        self.assertTrue(patched.rstrip().endswith("}  // namespace app"))

    def test_patch_is_idempotent(self):
        patched = patch_source(self.source)
        self.assertEqual(patch_source(patched), patched)

    def test_rejects_unrecognised_upstream_source(self):
        with self.assertRaises(ValueError):
            patch_source("namespace app { int changed; }\n")


if __name__ == "__main__":
    unittest.main()
