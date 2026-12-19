#!/usr/bin/env python3
"""Install the USA pool allocation and legacy video-command-buffer imports."""
from pathlib import Path
import sys

SOURCE = Path("runtime/kernel/xboxkrnl.cpp")
ANCHOR = "KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig) {"

EXPORTS = r'''// ExAllocatePoolWithTag(size, tag): the USA caller passes two arguments.
// The title uses this for kernel-owned scratch/object storage; the pool is
// backed by the same bounded native guest-system allocator as other HLE data.
KERNEL_EXPORT(0x0A, ExAllocatePoolWithTag) {
    const uint32_t size = a[0];
    if (!size) return 0;
    constexpr uint32_t kPoolPage = 0x1000u;
    const uint32_t adjusted = size < kPoolPage
        ? (size + kPoolPage - 1u) & ~(kPoolPage - 1u)
        : size;
    const uint32_t alignment = size < kPoolPage ? 8u : kPoolPage;
    return mem::AllocSystem(adjusted, alignment);
}

// The paired pool free is also used by objects reached through indirect
// callbacks; FreeSystem ignores an unknown base rather than freeing a range.
KERNEL_EXPORT(0x0F, ExFreePool) {
    if (a[0]) mem::FreeSystem(a[0]);
    return 0;
}

// The legacy command ring is not consumed by the native Vulkan renderer.
// Its state is host-owned, so this setter intentionally has no GPU side effect.
KERNEL_EXPORT(0x1D8, VdSetSystemCommandBuffer) { return 0; }

'''

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned pool/video {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    signatures = (
        "KERNEL_EXPORT(0x0A, ExAllocatePoolWithTag)",
        "KERNEL_EXPORT(0x0F, ExFreePool)",
        "KERNEL_EXPORT(0x1D8, VdSetSystemCommandBuffer)",
    )
    counts = [source.count(x) for x in signatures]
    if any(counts):
        if all(count == 1 for count in counts) and source.count(EXPORTS) == 1:
            return source
        raise ValueError("Partial, duplicate or conflicting USA pool/video import patch")
    return replace_once(source, ANCHOR, EXPORTS + ANCHOR, "XAudio export insertion")

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA pool/video import patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_pool_video_imports.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA pool allocation/free and legacy video command-buffer imports installed")

if __name__ == "__main__":
    main()
