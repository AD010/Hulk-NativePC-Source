#!/usr/bin/env python3
"""Add source-verified NtProtectVirtualMemory support to the pinned ReX runtime."""
from pathlib import Path
import sys

MEM_H = Path("runtime/kernel/memory.h")
MEM_CPP = Path("runtime/kernel/memory.cpp")
KERNEL_CPP = Path("runtime/kernel/xboxkrnl.cpp")

HEADER_OLD = """uint32_t AllocateVirtual(uint32_t& base, uint32_t& size, uint32_t type, uint32_t protect);
uint32_t FreeVirtual(uint32_t& base, uint32_t& size, uint32_t type);
"""
HEADER_NEW = """uint32_t AllocateVirtual(uint32_t& base, uint32_t& size, uint32_t type, uint32_t protect);
uint32_t FreeVirtual(uint32_t& base, uint32_t& size, uint32_t type);
uint32_t ProtectVirtual(uint32_t& base, uint32_t& size, uint32_t protect, uint32_t& old_protect);
uint32_t QueryProtect(uint32_t va);
"""

STATUS_OLD = """constexpr uint32_t kStatusMemoryNotAllocated = 0xC00000A0;
"""
STATUS_NEW = STATUS_OLD + """constexpr uint32_t kStatusAccessDenied = 0xC0000022;
"""

RES_OLD = """struct Reservation {
    uint32_t size;
    uint32_t protect;
    std::vector<uint8_t> commit;  // per page
};
"""
RES_NEW = """struct Reservation {
    uint32_t size;
    uint32_t protect;                 // allocation-time protection
    std::vector<uint8_t> commit;      // per 4 KB page
    std::vector<uint32_t> page_protect;  // current protection per committed page
};
"""

MARK_OLD = """static void MarkCommitted(Reservation& r, uint32_t start, uint32_t first, uint32_t end, uint8_t on) {
    for (uint32_t p = first; p < end; p += kPage) {
        uint8_t& c = r.commit[(p - start) / kPage];
        g_committed_pages += on;
        g_committed_pages -= c;
        c = on;
    }
}
"""
MARK_NEW = """static void MarkCommitted(Reservation& r, uint32_t start, uint32_t first, uint32_t end, uint8_t on) {
    for (uint32_t p = first; p < end; p += kPage) {
        const size_t index = (p - start) / kPage;
        uint8_t& c = r.commit[index];
        const uint8_t was_committed = c;
        g_committed_pages += on;
        g_committed_pages -= was_committed;
        c = on;
        if (on && !was_committed) r.page_protect[index] = r.protect;
        else if (!on) r.page_protect[index] = 0;
    }
}
"""

IMAGE_RES_OLD = """Reservation& r = g_reserved[b] = Reservation{e - b, 4, std::vector<uint8_t>((e - b) / kPage, 0)};"""
IMAGE_RES_NEW = """Reservation& r = g_reserved[b] = Reservation{
        e - b, 4, std::vector<uint8_t>((e - b) / kPage, 0),
        std::vector<uint32_t>((e - b) / kPage, 0)};"""

VIRTUAL_RES_OLD = """g_reserved[a] = Reservation{sz, protect, std::vector<uint8_t>(sz / kPage, 0)};"""
VIRTUAL_RES_NEW = """g_reserved[a] = Reservation{
        sz, protect, std::vector<uint8_t>(sz / kPage, 0),
        std::vector<uint32_t>(sz / kPage, 0)};"""

PROTECT_IMPL_OLD = """uint32_t FreeVirtual(uint32_t& base, uint32_t& size, uint32_t type) {
"""
PROTECT_IMPL_NEW = """// NtProtectVirtualMemory changes protection only inside one committed reservation.
// Execute permissions are rejected by the kernel export; PAGE_NOCACHE and
// PAGE_WRITECOMBINE are retained for Windows while the POSIX host uses the
// corresponding read/write access semantics.
uint32_t ProtectVirtual(uint32_t& base, uint32_t& size, uint32_t protect, uint32_t& old_protect) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (!size) return kStatusInvalidParameter;

    constexpr uint32_t kExecuteMask = 0xF0u;
    constexpr uint32_t kAllowedMask = 0xFFu | 0x200u | 0x400u;
    if (protect & kExecuteMask) return kStatusAccessDenied;
    if (protect & ~kAllowedMask) return kStatusInvalidParameter;

    const uint32_t basic = protect & 0xFFu;
    if (basic != 0x01u && basic != 0x02u && basic != 0x04u && basic != 0x08u)
        return kStatusInvalidParameter;

    const uint32_t page = PageSize(base);
    const uint32_t first = base & ~(page - 1u);
    const uint64_t requested_end = uint64_t(base) + size;
    const uint64_t aligned_end = (requested_end + page - 1u) & ~uint64_t(page - 1u);
    if (aligned_end > 0x100000000ull || aligned_end <= first)
        return kStatusInvalidParameter;

    uint32_t start = 0;
    Reservation* r = FindReservation(first, &start);
    if (!r) return kStatusMemoryNotAllocated;
    if (aligned_end > uint64_t(start) + r->size)
        return kStatusAccessDenied;

    const size_t first_index = (first - start) / kPage;
    const size_t page_count = size_t((aligned_end - first) / kPage);
    if (first_index + page_count > r->commit.size())
        return kStatusAccessDenied;
    for (size_t i = 0; i < page_count; ++i)
        if (!r->commit[first_index + i]) return kStatusNotCommitted;

#ifdef _WIN32
    DWORD host_protect = PAGE_NOACCESS;
    switch (basic) {
        case 0x02u: host_protect = PAGE_READONLY; break;
        case 0x04u: host_protect = PAGE_READWRITE; break;
        case 0x08u: host_protect = PAGE_WRITECOPY; break;
        default: break;
    }
    if (protect & 0x200u) host_protect |= PAGE_NOCACHE;
    if (protect & 0x400u) host_protect |= PAGE_WRITECOMBINE;
    DWORD ignored_old = 0;
    if (!VirtualProtect(g_base + first, size_t(aligned_end - first), host_protect, &ignored_old))
        return kStatusAccessDenied;
#else
    int host_protect = PROT_NONE;
    if (basic == 0x02u) host_protect = PROT_READ;
    else if (basic == 0x04u || basic == 0x08u) host_protect = PROT_READ | PROT_WRITE;
    if (mprotect(g_base + first, size_t(aligned_end - first), host_protect) != 0)
        return kStatusAccessDenied;
#endif

    old_protect = r->page_protect[first_index];
    for (size_t i = 0; i < page_count; ++i)
        r->page_protect[first_index + i] = protect;
    base = first;
    size = uint32_t(aligned_end - first);
    return 0;
}

uint32_t QueryProtect(uint32_t va) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (!IsCommitted(va)) return 0;
    uint32_t start = 0;
    const Reservation* r = FindReservation(va, &start);
    if (!r) return 4u;
    const size_t index = (va - start) / kPage;
    return index < r->page_protect.size() ? r->page_protect[index] : 0u;
}

uint32_t FreeVirtual(uint32_t& base, uint32_t& size, uint32_t type) {
"""

QUERY_OLD = """    uint32_t page = (addr - start) / kPage;
    uint8_t c = r->commit[page];
    uint32_t n = page;
    while (n < r->commit.size() && r->commit[n] == c) n++;
    out.base = start + page * kPage;
    out.alloc_base = start;
    out.alloc_protect = r->protect;
    out.size = (n - page) * kPage;
    out.state = c ? kMemCommit : kMemReserve;
    out.protect = c ? r->protect : 0;
"""
QUERY_NEW = """    uint32_t page = (addr - start) / kPage;
    uint8_t c = r->commit[page];
    uint32_t current_protect = c ? r->page_protect[page] : 0;
    uint32_t n = page;
    while (n < r->commit.size() && r->commit[n] == c &&
           (!c || r->page_protect[n] == current_protect)) n++;
    out.base = start + page * kPage;
    out.alloc_base = start;
    out.alloc_protect = r->protect;
    out.size = (n - page) * kPage;
    out.state = c ? kMemCommit : kMemReserve;
    out.protect = current_protect;
"""

KERNEL_OLD = """// (base in out, size in out, type)
KERNEL_EXPORT(0xDC, NtFreeVirtualMemory) {
"""
KERNEL_NEW = """// (base in out, size in out, type, protect, old protect out, debug memory)
KERNEL_EXPORT(0xE1, NtProtectVirtualMemory) {
    if (!a[0] || !a[1] || a[4]) return kInvalidParameter;
    uint32_t base = R32(a[0]);
    uint32_t size = R32(a[1]);
    uint32_t old_protect = 0;
    const uint32_t status = mem::ProtectVirtual(base, size, a[2], old_protect);
    if (status) return status;
    W32(a[0], base);
    W32(a[1], size);
    if (a[3]) W32(a[3], old_protect);
    return kSuccess;
}

// (base in out, size in out, type)
KERNEL_EXPORT(0xDC, NtFreeVirtualMemory) {
"""
KERNEL_QUERY_OLD = "KERNEL_EXPORT(0xC4, MmQueryAddressProtect) { return 4; }  // PAGE_READWRITE"
KERNEL_QUERY_NEW = "KERNEL_EXPORT(0xC4, MmQueryAddressProtect) { return mem::QueryProtect(a[0]); }"

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned NtProtectVirtualMemory {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_header(source: str) -> str:
    if "uint32_t ProtectVirtual(" in source:
        if HEADER_NEW in source:
            return source
        raise ValueError("Partial or conflicting memory.h NtProtectVirtualMemory patch")
    return replace_once(source, HEADER_OLD, HEADER_NEW, "memory.h")

def patch_memory(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if "uint32_t ProtectVirtual(uint32_t& base" in source:
        required = (MARK_NEW, IMAGE_RES_NEW, VIRTUAL_RES_NEW, QUERY_NEW,
                    "VirtualProtect(g_base + first", "mprotect(g_base + first",
                    "uint32_t QueryProtect(uint32_t va)", "r->page_protect[index]")
        if all(x in source for x in required):
            return source
        raise ValueError("Partial or conflicting memory.cpp NtProtectVirtualMemory patch")
    source = replace_once(source, STATUS_OLD, STATUS_NEW, "NTSTATUS")
    source = replace_once(source, RES_OLD, RES_NEW, "reservation metadata")
    source = replace_once(source, MARK_OLD, MARK_NEW, "commit tracking")
    source = replace_once(source, IMAGE_RES_OLD, IMAGE_RES_NEW, "image reservation")
    source = replace_once(source, VIRTUAL_RES_OLD, VIRTUAL_RES_NEW, "virtual reservation")
    source = replace_once(source, PROTECT_IMPL_OLD, PROTECT_IMPL_NEW, "protect operation")
    return replace_once(source, QUERY_OLD, QUERY_NEW, "query region metadata")

def patch_kernel(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if "KERNEL_EXPORT(0xE1, NtProtectVirtualMemory)" in source:
        if KERNEL_NEW in source and KERNEL_QUERY_NEW in source and KERNEL_QUERY_OLD not in source:
            return source
        raise ValueError("Partial or conflicting NtProtectVirtualMemory/MmQueryAddressProtect export patch")
    source = replace_once(source, KERNEL_OLD, KERNEL_NEW, "xboxkrnl export")
    return replace_once(source, KERNEL_QUERY_OLD, KERNEL_QUERY_NEW, "MmQueryAddressProtect export")

def patch_sdk(root: Path) -> None:
    paths = (root / MEM_H, root / MEM_CPP, root / KERNEL_CPP)
    originals = [p.read_text(encoding="utf-8") for p in paths]
    updated = [patch_header(originals[0]), patch_memory(originals[1]), patch_kernel(originals[2])]
    if [patch_header(updated[0]), patch_memory(updated[1]), patch_kernel(updated[2])] != updated:
        raise ValueError("NtProtectVirtualMemory patch is not idempotent")
    for path, content in zip(paths, updated):
        path.write_text(content, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_nt_protect_virtual_memory.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA NtProtectVirtualMemory HLE installed")

if __name__ == "__main__":
    main()
