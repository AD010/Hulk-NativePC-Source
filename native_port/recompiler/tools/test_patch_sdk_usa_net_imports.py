#!/usr/bin/env python3
"""Regression tests for the pinned-USA XAM Winsock/XNet export backport."""
from __future__ import annotations

import re
import sys
import tempfile
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None

from patch_sdk_usa_net_imports import MARKERS, patch_sdk, patch_source

FIXTURE = """namespace kernel {
thread_local uint32_t t_error = 0;
constexpr uint32_t kNetDown = 100;
constexpr uint32_t kXnAddrEthernet = 6;
struct Object {};
using ObjectRef = std::shared_ptr<Object>;
ObjectRef FromHandle(uint32_t);
bool CloseHandle(uint32_t);
void ResetEvent(Object&);
void Init();
void OwnXnAddr(uint8_t*);
XAM_EXPORT(0x1B, NetDll_WSAGetLastError) { return t_error; }

// WSA events are kernel events, manual reset as on Windows
XAM_EXPORT(0x1D, NetDll_WSACreateEvent) {
    auto o = std::make_shared<Object>(ObjType::Event);
    o->notification = true;
    return NewHandle(o);
}

// (count, events, wait all, timeout in ms, alertable)
XAM_EXPORT(0x21, NetDll_WSAWaitForMultipleEvents) { return 0; }

XAM_EXPORT(0x3A, NetDll_XNetServerToInAddr) { return kNetDown; }

// (caller, IN_ADDR, XNADDR out, key id out)
XAM_EXPORT(0x3C, NetDll_XNetInAddrToXnAddr) { return 0; }

// (caller, XNADDR out)
XAM_EXPORT(0x49, NetDll_XNetGetTitleXnAddr) {
    Init();
    OwnXnAddr(static_cast<uint8_t*>(HostPtr(a[1])));
    return kXnAddrEthernet;
}

XAM_EXPORT(0x4B, NetDll_XNetGetEthernetLinkStatus) { return 8; }
}
"""


def declarations(source: str) -> list[tuple[int, str]]:
    source = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
    return [(int(a, 0), n) for a, n in re.findall(
        r"\bXAM_EXPORT\s*\(\s*(0x[0-9a-f]+|\d+)\s*,\s*([A-Za-z_]\w*)",
        source, re.I)]


class NetImportPatchTests(unittest.TestCase):
    def test_exact_imports_and_runtime_semantics(self):
        out = patch_source(FIXTURE)
        expected = {
            0x1C: "NetDll_WSASetLastError",
            0x1E: "NetDll_WSACloseEvent",
            0x20: "NetDll_WSAResetEvent",
            0x3B: "NetDll_XNetTsAddrToInAddr",
            0x4A: "NetDll_XNetGetDebugXnAddr",
        }
        observed = dict(declarations(out))
        for ordinal, name in expected.items():
            self.assertEqual(observed[ordinal], name)
        self.assertIn("t_error = a[0];", out)
        self.assertIn("if (CloseHandle(a[0])) return 1;", out)
        self.assertIn("ResetEvent(*o);", out)
        self.assertIn("return kNetDown;", out)
        self.assertEqual(out.count("OwnXnAddr(static_cast<uint8_t*>(HostPtr(a[1])));"), 2)

    def test_idempotency_and_line_endings(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        for marker in MARKERS:
            self.assertEqual(out.count(marker), 1)

    def test_partial_and_changed_anchors_fail_closed(self):
        partial = FIXTURE + "\nXAM_EXPORT(0x1C, NetDll_WSASetLastError) { return 0; }\n"
        with self.assertRaises(ValueError):
            patch_source(partial)
        changed = FIXTURE.replace("NetDll_XNetServerToInAddr", "NetDll_XNetServerToInAddrChanged")
        with self.assertRaises(ValueError):
            patch_source(changed)

    def test_sdk_integration_is_unique(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        root = SDK_ROOT
        patch_sdk(root)
        patch_sdk(root)
        all_decls = []
        for path in (root / "runtime").rglob("*.cpp"):
            all_decls.extend(declarations(path.read_text(encoding="utf-8")))
        for ordinal, name in (
            (0x1C, "NetDll_WSASetLastError"),
            (0x1E, "NetDll_WSACloseEvent"),
            (0x20, "NetDll_WSAResetEvent"),
            (0x3B, "NetDll_XNetTsAddrToInAddr"),
            (0x4A, "NetDll_XNetGetDebugXnAddr"),
        ):
            self.assertEqual([n for o, n in all_decls if o == ordinal], [name])


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
