#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None
from patch_sdk_nt_protect_virtual_memory import (
    HEADER_NEW, MARK_NEW, QUERY_NEW, KERNEL_NEW, patch_header, patch_memory, patch_kernel, patch_sdk,
)

HEADER = """uint32_t AllocateVirtual(uint32_t& base, uint32_t& size, uint32_t type, uint32_t protect);
uint32_t FreeVirtual(uint32_t& base, uint32_t& size, uint32_t type);
"""
MEMORY = """constexpr uint32_t kStatusMemoryNotAllocated = 0xC00000A0;
struct Reservation {
    uint32_t size;
    uint32_t protect;
    std::vector<uint8_t> commit;  // per page
};
static void MarkCommitted(Reservation& r, uint32_t start, uint32_t first, uint32_t end, uint8_t on) {
    for (uint32_t p = first; p < end; p += kPage) {
        uint8_t& c = r.commit[(p - start) / kPage];
        g_committed_pages += on;
        g_committed_pages -= c;
        c = on;
    }
}
Reservation& r = g_reserved[b] = Reservation{e - b, 4, std::vector<uint8_t>((e - b) / kPage, 0)};
g_reserved[a] = Reservation{sz, protect, std::vector<uint8_t>(sz / kPage, 0)};
static uint32_t FreeVirtual(uint32_t& base, uint32_t& size, uint32_t type) {
    return 0;
}
bool QueryVirtual(uint32_t addr, RegionInfo& out) {
    uint32_t page = (addr - start) / kPage;
    uint8_t c = r->commit[page];
    uint32_t n = page;
    while (n < r->commit.size() && r->commit[n] == c) n++;
    out.base = start + page * kPage;
    out.alloc_base = start;
    out.alloc_protect = r->protect;
    out.size = (n - page) * kPage;
    out.state = c ? kMemCommit : kMemReserve;
    out.protect = c ? r->protect : 0;
    return true;
}
"""
KERNEL = """KERNEL_EXPORT(0xC4, MmQueryAddressProtect) { return 4; }  // PAGE_READWRITE
// (base in out, size in out, type)
KERNEL_EXPORT(0xDC, NtFreeVirtualMemory) {
    return kSuccess;
}
"""

class NtProtectPatchTests(unittest.TestCase):
    def test_header_exports_protect_api(self):
        out = patch_header(HEADER)
        self.assertIn(HEADER_NEW, out)
        self.assertEqual(patch_header(out), out)

    def test_memory_tracks_protection_per_committed_page(self):
        out = patch_memory(MEMORY)
        for token in (MARK_NEW, QUERY_NEW, "kStatusAccessDenied", "page_protect",
                      "VirtualProtect(g_base + first", "mprotect(g_base + first",
                      "uint32_t ProtectVirtual(uint32_t& base",
                      "uint32_t QueryProtect(uint32_t va)",
                      "r->page_protect[index]"):
            self.assertIn(token, out)
        self.assertEqual(patch_memory(out), out)

    def test_kernel_export_validates_and_writes_back_nt_arguments(self):
        out = patch_kernel(KERNEL)
        for token in ("KERNEL_EXPORT(0xE1, NtProtectVirtualMemory)",
                      "KERNEL_EXPORT(0xC4, MmQueryAddressProtect)",
                      "return mem::QueryProtect(a[0]);",
                      "if (!a[0] || !a[1] || a[4])",
                      "mem::ProtectVirtual(base, size, a[2], old_protect)",
                      "if (a[3]) W32(a[3], old_protect)"):
            self.assertIn(token, out)
        self.assertEqual(patch_kernel(out), out)

    def test_rejects_incomplete_or_drifted_sources(self):
        with self.assertRaises(ValueError):
            patch_memory(MEMORY.replace("uint32_t protect;", "uint32_t prot;"))
        with self.assertRaises(ValueError):
            patch_kernel("KERNEL_EXPORT(0xDC, NtFreeVirtualMemory) {}")

    def test_pinned_sdk_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        paths = [SDK_ROOT / x for x in ("runtime/kernel/memory.h",
                                        "runtime/kernel/memory.cpp",
                                        "runtime/kernel/xboxkrnl.cpp")]
        patch_sdk(SDK_ROOT)
        once = [p.read_text(encoding="utf-8") for p in paths]
        patch_sdk(SDK_ROOT)
        self.assertEqual([p.read_text(encoding="utf-8") for p in paths], once)
        self.assertIn("KERNEL_EXPORT(0xE1, NtProtectVirtualMemory)", once[2])
        self.assertIn("KERNEL_EXPORT(0xC4, MmQueryAddressProtect)", once[2])
        self.assertIn("return mem::QueryProtect(a[0]);", once[2])

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
