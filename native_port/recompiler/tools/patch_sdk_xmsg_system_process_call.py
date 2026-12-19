#!/usr/bin/env python3
"""Install the USA-imported XMsgSystemProcessCall XAM export."""
from pathlib import Path
import sys

SOURCE = Path("runtime/xam/xam.cpp")

OLD = """XAM_EXPORT(0x1F4, XMsgInProcessCall) {
    if (a[1] == kMsgInviteAccepted) return kHresultFail;
    uint32_t result = kErrorSuccess;
    if (MusicMessage(a[1], a[2], result)) return result;
    ReportMessage(a[0], a[1]);
    return kErrorSuccess;
}
"""

NEW = OLD + """
// USA imports XMsgSystemProcessCall at XAM ordinal 0x01F6. Its four
// arguments are app, message, caller-owned message block and block length.
// The existing XAM dispatcher owns the music-app message semantics.
XAM_EXPORT(0x1F6, XMsgSystemProcessCall) {
    if (a[3] && !a[2]) return kErrorInvalidParameter;
    if (a[1] == kMsgInviteAccepted) return kHresultFail;
    uint32_t result = kErrorSuccess;
    if (MusicMessage(a[1], a[2], result)) return result;
    ReportMessage(a[0], a[1]);
    return a[0] == kAppMusicPlayer ? kErrorSuccess : kErrorNotFound;
}
"""

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned XAM {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    signature = "XAM_EXPORT(0x1F6, XMsgSystemProcessCall)"
    if signature in source:
        if source.count(NEW) == 1 and source.count(signature) == 1:
            return source
        raise ValueError("Partial, duplicated or conflicting XMsgSystemProcessCall export")
    return replace_once(source, OLD, NEW, "XMsgSystemProcessCall")

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("XMsgSystemProcessCall patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_xmsg_system_process_call.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA XAM XMsgSystemProcessCall ordinal 0x01F6 installed")

if __name__ == "__main__":
    main()
