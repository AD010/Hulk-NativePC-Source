import unittest

from audit_static_runtime_package import validate_report


class StaticRuntimeAuditTests(unittest.TestCase):
    def test_accepts_fully_bundled_runtime_and_vulkan_driver_loader(self):
        report = {
            "binaries": {
                "HulkXexNative.exe": {
                    "kernel32.dll": "windows_system",
                    "vulkan-1.dll": "vulkan_loader_driver",
                    "avcodec-62.dll": "app_local",
                },
                "avcodec-62.dll": {
                    "bcrypt.dll": "windows_system",
                    "vcruntime140.dll": "system_vc_redist",
                },
            },
            "unresolved_external": [],
            "requires_system_vc_redist": ["vcruntime140.dll"],
        }
        validate_report(report)

    def test_rejects_unresolved_import(self):
        report = {
            "binaries": {"HulkXexNative.exe": {"missing.dll": "unresolved_external"}},
            "unresolved_external": ["missing.dll"],
        }
        with self.assertRaisesRegex(ValueError, "Unbundled non-system"):
            validate_report(report)

    def test_rejects_each_forbidden_runtime_family(self):
        for name in (
            "HulkXexNative.dll",
            "HulkXexNative_code.dll",
            "rexruntime.dll",
            "rexgpu-xenos.dll",
            "rexglue.dll",
            "NativeXRenderer.dll",
            "xenia.dll",
            "xenia-canary.dll",
        ):
            report = {
                "binaries": {"HulkXexNative.exe": {name: "app_local"}},
                "unresolved_external": [],
            }
            with self.subTest(name=name):
                with self.assertRaisesRegex(ValueError, "Forbidden ReX/Xenos/Xenia"):
                    validate_report(report)


if __name__ == "__main__":
    unittest.main()
