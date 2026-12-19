import sys
import unittest
from pathlib import Path
from patch_sdk_usa_kernel_imports import (
    APC_NEW, APC_OLD, MM_NEW, MM_OLD, SPIN_NEW, SPIN_OLD,
    TITLE_ANCHOR, TITLE_EXPORT, patch_sdk, patch_source,
)

FIXTURE = """#include "kernel/kernel.h"
namespace kernel {
KERNEL_EXPORT(0x15, ExRegisterTitleTerminateNotification) { return 0; }
KERNEL_EXPORT(0x4D, KeAcquireSpinLockAtRaisedIrql) {
    AcquireSpinLock(a[0]);
    return 0;
}

KERNEL_EXPORT(0x89, KeReleaseSpinLockFromRaisedIrql) {
    ReleaseSpinLock(a[0]);
    return 0;
}
KERNEL_EXPORT(0xBA, MmAllocatePhysicalMemoryEx) { return mem::AllocPhysical(a[1], a[2], a[3], a[4], a[5]); }
KERNEL_EXPORT(0xCF, NtClose) { return CloseHandle(a[0]) ? kSuccess : kInvalidHandle; }
}
"""

class UsaKernelImportPatchTests(unittest.TestCase):
    def test_fixture_matches_every_pinned_upstream_anchor(self):
        for anchor in (TITLE_ANCHOR, SPIN_OLD, MM_OLD, APC_OLD):
            self.assertEqual(FIXTURE.count(anchor), 1, repr(anchor))

    def test_xex_resource_section_lookup_uses_loaded_resource_map(self):
        out=patch_source(FIXTURE)
        self.assertIn("KERNEL_EXPORT(0x196, XexGetModuleSection)",out)
        self.assertIn("a[0] != g_title_module",out)
        self.assertIn("ReadAnsiString(a[1])",out)
        self.assertIn("LoadedImage()",out)
        self.assertIn("for (const xex::Resource& resource : image.resources)",out)
        self.assertIn("W32(a[2], resource.va)",out)
        self.assertIn("W32(a[3], resource.size)",out)
        self.assertEqual(out.count(TITLE_EXPORT),1)

    def test_ke_try_is_compare_exchange_not_a_blocking_lock(self):
        out=patch_source(FIXTURE)
        self.assertIn("KERNEL_EXPORT(0xAE, KeTryToAcquireSpinLockAtRaisedIrql)",out)
        self.assertIn("AtomicCompareSwap32(a[0], 0u, 1u) ? 1u : 0u",out)
        self.assertNotIn("AcquireSpinLock(a[0]);\n    return AtomicCompareSwap32",out)
        self.assertEqual(out.count(SPIN_NEW),1)

    def test_mm_allocate_uses_xdk_protection_and_full_range(self):
        out=patch_source(FIXTURE)
        self.assertIn("KERNEL_EXPORT(0xB9, MmAllocatePhysicalMemory)",out)
        self.assertIn("if (!(a[2] & (0x02u | 0x04u))) return 0u;",out)
        self.assertIn("mem::AllocPhysical(a[1], a[2], 0u, 0xFFFFFFFFu, 0u)",out)
        self.assertEqual(out.count(MM_NEW),1)

    def test_queue_apc_preserves_five_register_arguments(self):
        out=patch_source(FIXTURE)
        self.assertIn("KERNEL_EXPORT(0xE3, NtQueueApcThread)",out)
        self.assertIn("ObjectRef object = FromHandle(a[0]);",out)
        self.assertIn("object->type != ObjType::Thread",out)
        self.assertIn("QueueApc(*static_cast<Thread*>(object.get()), a[1], a[2], a[3], a[4])",out)
        self.assertEqual(out.count(APC_NEW),1)

    def test_idempotent_and_rejects_partial_or_drifted_upstream(self):
        out=patch_source(FIXTURE.replace("\n","\r\n"))
        self.assertNotIn("\r",out)
        self.assertEqual(patch_source(out),out)
        partial=FIXTURE.replace("KERNEL_EXPORT(0xCF, NtClose)",
                                "KERNEL_EXPORT(0xAE, KeTryToAcquireSpinLockAtRaisedIrql) {}\nKERNEL_EXPORT(0xCF, NtClose)")
        with self.assertRaises(ValueError): patch_source(partial)
        changed=FIXTURE.replace("AcquireSpinLock(a[0]);","AcquireSpinLock(a[1]);")
        with self.assertRaises(ValueError): patch_source(changed)

    def test_pinned_sdk_patch_is_idempotent(self):
        args=[x for x in sys.argv[1:] if not x.startswith("-") and Path(x).is_dir()]
        if not args: self.skipTest("SDK root not supplied")
        root=Path(args[0]); path=root/"runtime/kernel/xboxkrnl.cpp"
        patch_sdk(root); once=path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(path.read_text(encoding="utf-8"),once)
        for token in ("KERNEL_EXPORT(0x196, XexGetModuleSection)",
                      "KERNEL_EXPORT(0xAE, KeTryToAcquireSpinLockAtRaisedIrql)",
                      "KERNEL_EXPORT(0xB9, MmAllocatePhysicalMemory)",
                      "KERNEL_EXPORT(0xE3, NtQueueApcThread)"):
            self.assertIn(token,once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
