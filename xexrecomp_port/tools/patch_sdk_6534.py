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

def blob_hash(source):
    raw = source.encode("utf-8")
    return hashlib.sha1(b"blob " + str(len(raw)).encode() + b"\0" + raw).hexdigest()

def patch(source):
    if source.count(INCLUDE_NEW) == 1 and source.count(NEW) == 1:
        original = source.replace(INCLUDE_NEW, INCLUDE).replace(NEW, OLD)
        if blob_hash(original) != BLOB:
            raise ValueError("Modified SDK outside verified Hulk patch")
        return source
    if blob_hash(source) != BLOB or source.count(INCLUDE) != 1 or source.count(OLD) != 1:
        raise ValueError("Unexpected upstream D3D9 source")
    return source.replace(INCLUDE, INCLUDE_NEW).replace(OLD, NEW)

if __name__ == "__main__":
    p = Path(sys.argv[1]) / "runtime/xdk/d3d9.cpp"
    source = p.read_text(encoding="utf-8")
    result = patch(source)
    if result != source:
        p.write_text(result, encoding="utf-8", newline="\n")
    print("Pinned 6534 predication patch verified")
