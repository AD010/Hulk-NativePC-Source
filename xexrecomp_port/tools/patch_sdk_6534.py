#!/usr/bin/env python3
"""Apply the USA-specific CPU shadow replacement to a pinned private SDK copy."""
import hashlib
from pathlib import Path
import sys

BLOB = "bd5c68091c64fcd62b005dacad9e2a2c93b4e137"
INCLUDE = "#include \"xdk/layout.h\"\n"
INCLUDE_NEW = INCLUDE + '#include "hulk_6534_predication.h"\n'
OLD = "    uint32_t select = uint32_t(ctx.r[4]);\n    GUEST_ORIG(D3DDevice_SetPredication)(ctx, base);\n    std::lock_guard lock(g_lock);\n    g_tiling.select = select;"
NEW = "    (void)base;\n    uint32_t select = uint32_t(ctx.r[4]);\n    std::lock_guard lock(g_lock);\n    ::hulk::xex6534::SetPredication(uint32_t(ctx.r[3]), select,\n        [](uint32_t a) { return R8(a); },\n        [](uint32_t a) { return R32(a); },\n        [](uint32_t a, uint8_t v) { W8(a, v); },\n        [](uint32_t a, uint32_t v) { W32(a, v); });\n    g_tiling.select = select;"

REGISTER_OLD = "            for (uint32_t k = 0; k < regs; k++) s.regs[at + k] = R32(dev + kDevBanks[b] + (i + k) * 4);"
REGISTER_NEW = "            for (uint32_t k = 0; k < regs; k++) {\n                // 6534 emits zero PA_SC_WINDOW_OFFSET outside tiling\n                // (8287BDA0), or negative tile origin in its EDRAM path\n                // (8287BE74..8287BED0). Native tiling uses full surfaces\n                // and SelectedTiles scissoring instead of local tiles.\n                // Keep the real shadow scissor TL/BR; never read a tile\n                // displacement from an unproved guest device word.\n                s.regs[at + k] = (b == 1 && i + k == 0) ? 0u :\n                    R32(dev + kDevBanks[b] + (i + k) * 4);\n            }"

def blob_hash(source):
    raw = source.encode("utf-8")
    return hashlib.sha1(b"blob " + str(len(raw)).encode() + b"\0" + raw).hexdigest()

def patch(source):
    # Accept the pristine pinned source, or the preceding verified
    # predication-only patch, or the complete current patch. Normalize
    # first, and reject all unrelated local SDK edits.
    original = source
    pairs = ((INCLUDE, INCLUDE_NEW), (OLD, NEW), (REGISTER_OLD, REGISTER_NEW))
    for before, after in pairs:
        if original.count(after) == 1:
            original = original.replace(after, before)
    if blob_hash(original) != BLOB or any(original.count(before) != 1 for before, _ in pairs):
        raise ValueError("Unexpected upstream D3D9 source")
    for before, after in pairs:
        original = original.replace(before, after)
    return original

if __name__ == "__main__":
    p = Path(sys.argv[1]) / "runtime/xdk/d3d9.cpp"
    source = p.read_text(encoding="utf-8")
    result = patch(source)
    if result != source:
        p.write_text(result, encoding="utf-8", newline="\n")
    print("Pinned 6534 predication and full-target window register patch verified")
