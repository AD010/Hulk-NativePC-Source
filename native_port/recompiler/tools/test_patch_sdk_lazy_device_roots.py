#!/usr/bin/env python3
import sys
import tempfile
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None
from patch_sdk_lazy_device_roots import (
    MOUNT_NEW, OPEN_NEW, patch_sdk, patch_source,
)

FIXTURE = r'''void MountDefaults(const std::string& game_dir, const std::string& data_dir) {
    std::lock_guard<std::mutex> lock(g_links_lock);
    g_data_dir = data_dir;
    fs::path d = data_dir;
    g_devices[kCdRom] = game_dir;
    g_devices["\\DEVICE\\HARDDISK0\\PARTITION1"] = d / "hdd";
    g_devices["\\DEVICE\\HARDDISK0\\CACHE0"] = d / "cache0";
    g_devices["\\DEVICE\\HARDDISK0\\CACHE1"] = d / "cache1";
    for (auto& [k, v] : g_devices) {
        std::error_code ec;
        if (k != kCdRom) fs::create_directories(v, ec);
    }
    g_links["\\??\\GAME:"] = "\\Device\\Cdrom0";
    g_links["\\??\\D:"] = "\\Device\\Cdrom0";
}

uint32_t OpenHostFile(const std::string& host, bool exists, const OpenRequest& r) {
    FileMode m = ModeFor(r.disposition, exists);
    if (!m.mode) {
        if (m.status == kObjectNameNotFound) Report("missing %s", r.name.c_str());
        IoStatus(r.iosb, m.status, m.info);
        return m.status;
    }
    // a file in a missing folder fails as on the console
    std::error_code ec;
    if (!exists && !fs::is_directory(fs::path(host).parent_path(), ec)) {
        IoStatus(r.iosb, kObjectPathNotFound, 0);
        return kObjectPathNotFound;
    }
    FILE* fp = std::fopen(host.c_str(), m.mode);
    return fp ? kSuccess : kAccessDenied;
}
'''

class LazyDeviceRootTests(unittest.TestCase):
    def test_mount_does_not_create_hdd_or_cache_dirs(self):
        out = patch_source(FIXTURE)
        mount = out[out.index("void MountDefaults"):out.index("uint32_t OpenHostFile")]
        self.assertIn(MOUNT_NEW, mount)
        self.assertNotIn("fs::create_directories", mount)
        self.assertNotIn("for (auto& [k, v] : g_devices)", mount)

    def test_first_file_create_materializes_only_a_registered_device_root(self):
        out = patch_source(FIXTURE)
        body = out[out.index("uint32_t OpenHostFile"):]
        self.assertIn(OPEN_NEW, body)
        self.assertIn("entry.second.lexically_normal() == parent.lexically_normal()", body)
        self.assertIn("if (mounted_root) fs::create_directories(parent, ec);", body)
        self.assertIn("entry.first != kCdRom", body)

    def test_missing_child_directory_still_fails(self):
        out = patch_source(FIXTURE)
        body = out[out.index("uint32_t OpenHostFile"):]
        self.assertLess(body.index("if (mounted_root)"), body.index("if (!fs::is_directory(parent, ec) || ec)"))
        self.assertIn("return kObjectPathNotFound;", body)

    def test_crlf_and_idempotency(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)

    def test_reject_partial_and_unknown_upstream(self):
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace(
                "    for (auto& [k, v] : g_devices) {\n",
                "    // removed incomplete loop\n"
            ))
        with self.assertRaises(ValueError):
            patch_source("void MountDefaults() {}\n")

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        path = SDK_ROOT / "runtime/kernel/files.cpp"
        patch_sdk(SDK_ROOT)
        once = path.read_text(encoding="utf-8")
        patch_sdk(SDK_ROOT)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn(MOUNT_NEW, once)
        self.assertIn(OPEN_NEW, once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
