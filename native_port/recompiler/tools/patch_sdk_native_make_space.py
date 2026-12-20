#!/usr/bin/env python3
"""Keep the original USA MakeSpace body on the native EoR path."""
import hashlib
from pathlib import Path
import sys

START = "HLE_FUNC(D3D_MakeSpace) {\n"
BODY_SHA256 = "932d68c26292bc3a1c0a1bbd5c07209b58706d2d909692abef33d53000439d93"
NATIVE = """#if defined(HULK_EOR_ONLY)
// USA 82886428 maintains the original device ring and fence chronology.
// The generic HLE fabricates a scratch ring and calls the retired GPU backend
// for writeback. Preserve the guest body for the native EoR capture path.
PPC_EXTERN_FUNC(GUEST_ORIG(D3D_MakeSpace));
PPC_FUNC(GUEST(D3D_MakeSpace)) {
    GUEST_ORIG(D3D_MakeSpace)(ctx, base);
}
#else
"""
END = "#endif // HULK_EOR_ONLY\n"


def unpatch(source: str) -> str:
    if NATIVE not in source:
        return source
    if source.count(NATIVE) != 1:
        raise ValueError("duplicate native MakeSpace guards")
    start = source.index(NATIVE)
    body_start = start + len(NATIVE)
    if not source.startswith(START, body_start):
        raise ValueError("invalid native MakeSpace guard")
    end = source.index("\n}\n", body_start) + 3
    if (hashlib.sha256(source[body_start:end].encode()).hexdigest() != BODY_SHA256
            or not source[end:].startswith(END)):
        raise ValueError("invalid guarded MakeSpace body")
    return source[:start] + source[body_start:end] + source[end+len(END):]


def patch(source: str) -> str:
    if source.count(START) != 1:
        raise ValueError("expected exactly one USA MakeSpace HLE")
    start = source.index(START)
    end = source.index("\n}\n", start) + 3
    body = source[start:end]
    if hashlib.sha256(body.encode()).hexdigest() != BODY_SHA256:
        raise ValueError("unexpected USA MakeSpace HLE body")
    if source[max(0, start-len(NATIVE)):start] == NATIVE:
        if not source[end:].startswith(END):
            raise ValueError("incomplete native MakeSpace guard")
        return source
    if "PPC_FUNC(GUEST(D3D_MakeSpace))" in source:
        raise ValueError("conflicting native MakeSpace override")
    return source[:start] + NATIVE + body + END + source[end:]


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_sdk_native_make_space.py SDK_ROOT")
    path = Path(sys.argv[1]) / "runtime/xdk/d3d9.cpp"
    source = path.read_text(encoding="utf-8")
    result = patch(source)
    if patch(result) != result:
        raise ValueError("native MakeSpace patch is not idempotent")
    if result != source:
        path.write_text(result, encoding="utf-8", newline="\n")
    print("[HULK/XEX-MAKESPACE] native EoR calls the original USA body")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
