#!/usr/bin/env python3
"""Install the verified object-name lookup used by the Hulk USA title."""
from pathlib import Path
import sys

SOURCE = Path("runtime/kernel/xboxkrnl.cpp")
ANCHOR = """// objects and waits

KERNEL_EXPORT(0xCF, NtClose) { return CloseHandle(a[0]) ? kSuccess : kInvalidHandle; }
"""
INSERT = """// Object names used by the title's OBJECT_ATTRIBUTES are UTF-8/ANSI guest
// strings at +4. Xenia's source-level ABI ignores object_type and parse
// context for this call and resolves the name in the kernel object table.
KERNEL_EXPORT(0x10D, ObOpenObjectByName) {
    if (!a[0] || !a[3]) return kInvalidParameter;
    const uint32_t name_address = R32(a[0] + 4u);
    if (!name_address) return kObjectNameNotFound;
    const std::string name = ReadAnsiString(name_address);
    if (name.empty()) return kObjectNameNotFound;
    ObjectRef object = FindNamed(name);
    if (!object) return kObjectNameNotFound;
    W32(a[3], NewHandle(object));
    return kSuccess;
}

// objects and waits

KERNEL_EXPORT(0xCF, NtClose) { return CloseHandle(a[0]) ? kSuccess : kInvalidHandle; }
"""

def replace_once(source: str, old: str, new: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned ObOpenObjectByName anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if "KERNEL_EXPORT(0x10D, ObOpenObjectByName)" in source:
        if (source.count(INSERT) == 1 and
            source.count("KERNEL_EXPORT(0x10D, ObOpenObjectByName)") == 1):
            return source
        raise ValueError("Partial or conflicting ObOpenObjectByName export patch")
    return replace_once(source, ANCHOR, INSERT)

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("ObOpenObjectByName patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_ob_open_object_by_name.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA ObOpenObjectByName HLE installed")

if __name__ == "__main__":
    main()
