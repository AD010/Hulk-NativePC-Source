import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None
from patch_sdk_xmsg_system_process_call import NEW, OLD, patch_sdk, patch_source

FIXTURE = """namespace kernel {
namespace xam {
constexpr uint32_t kAppMusicPlayer = 0xFA;
constexpr uint32_t kMsgInviteAccepted = 0x58023;
constexpr uint32_t kHresultFail = 0x80004005;
}
XAM_EXPORT(0x1F4, XMsgInProcessCall) {
    if (a[1] == kMsgInviteAccepted) return kHresultFail;
    uint32_t result = kErrorSuccess;
    if (MusicMessage(a[1], a[2], result)) return result;
    ReportMessage(a[0], a[1]);
    return kErrorSuccess;
}
}
"""

class XMsgSystemProcessCallTests(unittest.TestCase):
    def test_adds_exact_xam_ordinal_and_four_argument_abi(self):
        out = patch_source(FIXTURE)
        self.assertEqual(out.count("XAM_EXPORT(0x1F6, XMsgSystemProcessCall)"), 1)
        self.assertIn("if (a[3] && !a[2]) return kErrorInvalidParameter;", out)
        self.assertIn("MusicMessage(a[1], a[2], result)", out)
        self.assertIn("return a[0] == kAppMusicPlayer ? kErrorSuccess : kErrorNotFound;", out)
        self.assertEqual(out.count(NEW), 1)

    def test_uses_same_title_message_handler_without_copying_buffers(self):
        out = patch_source(FIXTURE)
        body = out[out.index("XAM_EXPORT(0x1F6"):]
        self.assertIn("a[0]", body)
        self.assertIn("a[1]", body)
        self.assertIn("a[2]", body)
        self.assertIn("a[3]", body)
        self.assertNotIn("memcpy", body)
        self.assertNotIn("memset", body)

    def test_invite_accepted_path_and_unhandled_app_result(self):
        out = patch_source(FIXTURE)
        body = out[out.index("XAM_EXPORT(0x1F6"):]
        self.assertIn("if (a[1] == kMsgInviteAccepted) return kHresultFail;", body)
        self.assertIn("return a[0] == kAppMusicPlayer ? kErrorSuccess : kErrorNotFound;", body)

    def test_idempotency_crlf_and_partial_patch_rejection(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        partial = FIXTURE.replace(
            "}\n}",
            "}\nXAM_EXPORT(0x1F6, XMsgSystemProcessCall) {}\n}",
        )
        with self.assertRaises(ValueError):
            patch_source(partial)
        changed = FIXTURE.replace("XAM_EXPORT(0x1F4, XMsgInProcessCall)",
                                  "XAM_EXPORT(0x1F5, XMsgInProcessCall)")
        with self.assertRaises(ValueError):
            patch_source(changed)

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        path = SDK_ROOT / "runtime/xam/xam.cpp"
        patch_sdk(SDK_ROOT)
        once = path.read_text(encoding="utf-8")
        patch_sdk(SDK_ROOT)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn("XAM_EXPORT(0x1F6, XMsgSystemProcessCall)", once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
