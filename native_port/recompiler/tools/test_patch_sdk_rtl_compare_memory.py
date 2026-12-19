import sys
import unittest
from pathlib import Path
from patch_sdk_rtl_compare_memory import EXPORT_NEW, HEADER_DEST, INCLUDE_NEW, patch_sdk, patch_source

FIXTURE = """#include <algorithm>
#include <cstdint>
#include "kernel/exports.h"
namespace kernel {
KERNEL_EXPORT(0x11B, RtlCompareMemoryUlong) {
    return 0;
}
}  // namespace kernel
"""

class RtlCompareMemoryPatchTests(unittest.TestCase):
    def test_adds_exact_ordinal_and_three_argument_adapter(self):
        out=patch_source(FIXTURE)
        self.assertEqual(out.count(INCLUDE_NEW),1)
        self.assertEqual(out.count("KERNEL_EXPORT(0x11A, RtlCompareMemory)"),1)
        self.assertIn("HostPtr(a[0])",out)
        self.assertIn("HostPtr(a[1])",out)
        self.assertIn("CountEqualBytes(first, second, a[2])",out)
        self.assertEqual(out.count(EXPORT_NEW),1)

    def test_adapter_uses_total_equal_byte_count_not_memcmp(self):
        out=patch_source(FIXTURE)
        body=out[out.index("KERNEL_EXPORT(0x11A"):out.index("KERNEL_EXPORT(0x11B")]
        self.assertIn("hulk::rtl::CountEqualBytes",body)
        self.assertNotIn("memcmp",body)

    def test_idempotency_and_crlf(self):
        out=patch_source(FIXTURE.replace("\n","\r\n"))
        self.assertNotIn("\r",out)
        self.assertEqual(patch_source(out),out)
        self.assertEqual(out.count(EXPORT_NEW),1)

    def test_rejects_partial_or_drifted_patch(self):
        partial=FIXTURE.replace('#include "kernel/exports.h"\n',
                                '#include "kernel/exports.h"\n#include "hulk_rtl_compare_memory.h"\n')
        with self.assertRaises(ValueError): patch_source(partial)
        changed=FIXTURE.replace("KERNEL_EXPORT(0x11B, RtlCompareMemoryUlong)",
                                "KERNEL_EXPORT(0x11C, RtlCompareMemoryUlong)")
        with self.assertRaises(ValueError): patch_source(changed)

    def test_pinned_sdk_patch_is_idempotent(self):
        args=[x for x in sys.argv[1:] if not x.startswith("-") and Path(x).is_dir()]
        if not args: self.skipTest("SDK root not supplied")
        root=Path(args[0]); source=root/"runtime/kernel/rtl.cpp"; helper=root/HEADER_DEST
        patch_sdk(root)
        once_source=source.read_text(encoding="utf-8"); once_helper=helper.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(source.read_text(encoding="utf-8"),once_source)
        self.assertEqual(helper.read_text(encoding="utf-8"),once_helper)
        self.assertIn("KERNEL_EXPORT(0x11A, RtlCompareMemory)",once_source)
        self.assertIn("CountEqualBytes",once_helper)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
