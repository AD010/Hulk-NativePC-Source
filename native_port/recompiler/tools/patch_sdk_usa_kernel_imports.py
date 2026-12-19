#!/usr/bin/env python3
"""Install USA-verified xboxkrnl kernel services in the pinned XEXRecomp runtime."""
from pathlib import Path
import sys

SOURCE = Path("runtime/kernel/xboxkrnl.cpp")

TITLE_ANCHOR = "KERNEL_EXPORT(0x15, ExRegisterTitleTerminateNotification) { return 0; }"
TITLE_EXPORT = """KERNEL_EXPORT(0x15, ExRegisterTitleTerminateNotification) { return 0; }

// The direct USA caller passes the title LDR entry and an ANSI_STRING resource
// name. XEX_HEADER_RESOURCE_INFO records carry the actual guest VA and size.
KERNEL_EXPORT(0x196, XexGetModuleSection) {
    if (!a[0] || a[0] != g_title_module || !a[1] || !a[2] || !a[3])
        return kInvalidHandle;
    if (!mem::IsCommitted(a[1]) || !mem::IsCommitted(a[1] + 4u) ||
        !mem::IsCommitted(a[2]) || !mem::IsCommitted(a[3]))
        return kInvalidParameter;
    const std::string name = ReadAnsiString(a[1]);
    if (name.empty()) return kInvalidParameter;
    const xex::Image& image = LoadedImage();
    for (const xex::Resource& resource : image.resources) {
        if (resource.name == name) {
            W32(a[2], resource.va);
            W32(a[3], resource.size);
            return kSuccess;
        }
    }
    return 0xC0000225u;  // STATUS_NOT_FOUND
}"""

SPIN_OLD = """KERNEL_EXPORT(0x4D, KeAcquireSpinLockAtRaisedIrql) {
    AcquireSpinLock(a[0]);
    return 0;
}

KERNEL_EXPORT(0x89, KeReleaseSpinLockFromRaisedIrql) {
"""
SPIN_NEW = """KERNEL_EXPORT(0x4D, KeAcquireSpinLockAtRaisedIrql) {
    AcquireSpinLock(a[0]);
    return 0;
}

// The USA callers supply the lock word in r3; IRQL is already raised.
KERNEL_EXPORT(0xAE, KeTryToAcquireSpinLockAtRaisedIrql) {
    return AtomicCompareSwap32(a[0], 0u, 1u) ? 1u : 0u;
}

KERNEL_EXPORT(0x89, KeReleaseSpinLockFromRaisedIrql) {
"""

MM_OLD = "KERNEL_EXPORT(0xBA, MmAllocatePhysicalMemoryEx) { return mem::AllocPhysical(a[1], a[2], a[3], a[4], a[5]); }"
MM_NEW = """// Non-Ex allocation spans the complete physical address range.
KERNEL_EXPORT(0xB9, MmAllocatePhysicalMemory) {
    if (!(a[2] & (0x02u | 0x04u))) return 0u;  // X_PAGE_READONLY | X_PAGE_READWRITE
    return mem::AllocPhysical(a[1], a[2], 0u, 0xFFFFFFFFu, 0u);
}

KERNEL_EXPORT(0xBA, MmAllocatePhysicalMemoryEx) { return mem::AllocPhysical(a[1], a[2], a[3], a[4], a[5]); }"""

APC_OLD = "KERNEL_EXPORT(0xCF, NtClose) { return CloseHandle(a[0]) ? kSuccess : kInvalidHandle; }"
APC_NEW = """// Queue a normal APC for delivery by the target thread at its next alertable wait.
KERNEL_EXPORT(0xE3, NtQueueApcThread) {
    ObjectRef object = FromHandle(a[0]);
    if (!object || object->type != ObjType::Thread) {
        LOGR("NtQueueApcThread: invalid thread handle %08X", a[0]);
        return 0u;
    }
    if (!a[1]) {
        LOGR("NtQueueApcThread: null APC routine for thread handle %08X", a[0]);
        return 0u;
    }
    QueueApc(*static_cast<Thread*>(object.get()), a[1], a[2], a[3], a[4]);
    return 0u;
}

KERNEL_EXPORT(0xCF, NtClose) { return CloseHandle(a[0]) ? kSuccess : kInvalidHandle; }"""

MARKERS = (TITLE_EXPORT, SPIN_NEW, MM_NEW, APC_NEW)
EXPORT_SIGNATURES = (
    "KERNEL_EXPORT(0x196, XexGetModuleSection)",
    "KERNEL_EXPORT(0xAE, KeTryToAcquireSpinLockAtRaisedIrql)",
    "KERNEL_EXPORT(0xB9, MmAllocatePhysicalMemory)",
    "KERNEL_EXPORT(0xE3, NtQueueApcThread)",
)

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned USA xboxkrnl {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    counts = [source.count(marker) for marker in MARKERS]
    signatures = [source.count(signature) for signature in EXPORT_SIGNATURES]
    if any(counts) or any(signatures):
        if all(count == 1 for count in counts) and all(count == 1 for count in signatures):
            return source
        raise ValueError("Partial, duplicated or conflicting USA kernel API patch")
    source = replace_once(source, TITLE_ANCHOR, TITLE_EXPORT, "XexGetModuleSection")
    source = replace_once(source, SPIN_OLD, SPIN_NEW, "KeTryToAcquireSpinLockAtRaisedIrql")
    source = replace_once(source, MM_OLD, MM_NEW, "MmAllocatePhysicalMemory")
    source = replace_once(source, APC_OLD, APC_NEW, "NtQueueApcThread")
    return source

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA kernel API patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_usa_kernel_imports.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA XexGetModuleSection, KeTryToAcquireSpinLockAtRaisedIrql, MmAllocatePhysicalMemory and NtQueueApcThread installed")

if __name__ == "__main__":
    main()
