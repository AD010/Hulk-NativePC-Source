#!/usr/bin/env python3
"""Backport USA-used XAM Winsock/XNet exports into the pinned XEXRecomp SDK."""
from pathlib import Path
import sys

SOURCE = Path("runtime/xam/net.cpp")

WSA_ERROR_OLD = """XAM_EXPORT(0x1B, NetDll_WSAGetLastError) { return t_error; }
"""
WSA_ERROR_NEW = WSA_ERROR_OLD + """
// (error): per-thread Winsock last-error state, as in the current upstream runtime.
XAM_EXPORT(0x1C, NetDll_WSASetLastError) {
    t_error = a[0];
    return 0;
}
"""

WSA_EVENT_OLD = """XAM_EXPORT(0x1D, NetDll_WSACreateEvent) {
    auto o = std::make_shared<Object>(ObjType::Event);
    o->notification = true;
    return NewHandle(o);
}
"""
WSA_EVENT_NEW = WSA_EVENT_OLD + """
constexpr uint32_t kWsaInvalidHandleForEvent = 6;

// (event): 1, or 0 when the handle is not one
XAM_EXPORT(0x1E, NetDll_WSACloseEvent) {
    if (CloseHandle(a[0])) return 1;
    t_error = kWsaInvalidHandleForEvent;
    return 0;
}

// (event): 1, or 0 when the handle is not one
XAM_EXPORT(0x20, NetDll_WSAResetEvent) {
    ObjectRef o = FromHandle(a[0]);
    if (!o) {
        t_error = kWsaInvalidHandleForEvent;
        return 0;
    }
    ResetEvent(*o);
    return 1;
}
"""

XNET_SERVER_OLD = "XAM_EXPORT(0x3A, NetDll_XNetServerToInAddr) { return kNetDown; }"
XNET_SERVER_NEW = XNET_SERVER_OLD + """

// Title Server-to-address translation requires the console service, unavailable to an offline PC title.
XAM_EXPORT(0x3B, NetDll_XNetTsAddrToInAddr) { return kNetDown; }
"""

XNET_ADDRESS_OLD = """XAM_EXPORT(0x49, NetDll_XNetGetTitleXnAddr) {
    Init();
    OwnXnAddr(static_cast<uint8_t*>(HostPtr(a[1])));
    return kXnAddrEthernet;
}
"""
XNET_ADDRESS_NEW = XNET_ADDRESS_OLD + """
// (caller, XNADDR out): debug/system-link address uses the same native host address.
XAM_EXPORT(0x4A, NetDll_XNetGetDebugXnAddr) {
    Init();
    OwnXnAddr(static_cast<uint8_t*>(HostPtr(a[1])));
    return kXnAddrEthernet;
}
"""

MARKERS = (
    "XAM_EXPORT(0x1C, NetDll_WSASetLastError)",
    "XAM_EXPORT(0x1E, NetDll_WSACloseEvent)",
    "XAM_EXPORT(0x20, NetDll_WSAResetEvent)",
    "XAM_EXPORT(0x3B, NetDll_XNetTsAddrToInAddr)",
    "XAM_EXPORT(0x4A, NetDll_XNetGetDebugXnAddr)",
)
INSERTS = (WSA_ERROR_NEW, WSA_EVENT_NEW, XNET_SERVER_NEW, XNET_ADDRESS_NEW)


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"pinned USA XAM net anchor {label!r}: found {count}, expected 1")
    return source.replace(old, new, 1)


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    present = [source.count(marker) for marker in MARKERS]
    if any(present):
        if all(n == 1 for n in present) and all(source.count(block) == 1 for block in INSERTS):
            return source
        raise ValueError("partial, duplicated or conflicting USA net import patch")
    source = replace_once(source, WSA_ERROR_OLD, WSA_ERROR_NEW, "WSASetLastError")
    source = replace_once(source, WSA_EVENT_OLD, WSA_EVENT_NEW, "WSACloseEvent/WSAResetEvent")
    source = replace_once(source, XNET_SERVER_OLD, XNET_SERVER_NEW, "XNetTsAddrToInAddr")
    source = replace_once(source, XNET_ADDRESS_OLD, XNET_ADDRESS_NEW, "XNetGetDebugXnAddr")
    if any(source.count(marker) != 1 for marker in MARKERS):
        raise ValueError("USA net import patch produced an incomplete export set")
    return source


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA net import patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_usa_net_imports.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/USA-XAM] installed WSASetLastError, WSACloseEvent, WSAResetEvent, XNetTsAddrToInAddr and XNetGetDebugXnAddr")


if __name__ == "__main__":
    main()
