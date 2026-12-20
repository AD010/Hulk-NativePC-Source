#!/usr/bin/env python3
"""Remove the obsolete MakeSpace wrapper from previously configured SDKs.

The original body accesses GPU MMIO. Calling it directly on Windows is
unsafe until the native submission and completion paths replace those
accesses. Do not install the old wrapper again.
"""
import hashlib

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
