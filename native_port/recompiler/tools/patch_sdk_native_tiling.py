#!/usr/bin/env python3
"""Capture USA tiling boundaries while retaining their original guest bodies."""
import hashlib
from pathlib import Path
import sys

BODY_HASHES = {
    "D3DDevice_BeginTiling": "e495ecb67923dac28a4402a4200d71c3365d06371f18b4695975ec150950dcc2",
    "D3DDevice_EndTiling": "b75da42e75b5cf4eda0a56e1a0d5918c37a9eb9c5402d311a8eeae9f5bf18723",
}
NAMES = {
    "D3DDevice_BeginTiling": "HULK_XEX_D3DDEVICE_BEGIN_TILING",
    "D3DDevice_EndTiling": "HULK_XEX_D3DDEVICE_END_TILING",
}
END = "#endif // HULK_EOR_ONLY\n"


def native_wrapper(name: str) -> str:
    return f"""#if defined(HULK_EOR_ONLY)
// Record the boundary before the original body issues nested Clear/Resolve.
PPC_EXTERN_FUNC(GUEST_ORIG({name}));
PPC_FUNC(GUEST({name})) {{
    const int32_t status = ::hulk::xex6534::DispatchSourceCall({NAMES[name]}, ctx, base);
    if (status != HULK_XEX_BRIDGE_OK) NativeEorCaptureRequired();
    GUEST_ORIG({name})(ctx, base);
}}
#else
"""


def unpatch(source: str) -> str:
    for name, digest in BODY_HASHES.items():
        wrapper = native_wrapper(name)
        if wrapper not in source:
            continue
        if source.count(wrapper) != 1:
            raise ValueError(f"duplicate native {name} guards")
        start = source.index(wrapper)
        body_start = start + len(wrapper)
        if not source.startswith(f"HLE_FUNC({name}) {{\n", body_start):
            raise ValueError(f"invalid native {name} guard")
        end = source.index("\n}\n", body_start) + 3
        if (hashlib.sha256(source[body_start:end].encode()).hexdigest() != digest
                or not source[end:].startswith(END)):
            raise ValueError(f"invalid guarded {name} body")
        source = source[:start] + source[body_start:end] + source[end+len(END):]
    return source


def patch(source: str) -> str:
    for name, digest in BODY_HASHES.items():
        start_marker = f"HLE_FUNC({name}) {{\n"
        if source.count(start_marker) != 1:
            raise ValueError(f"expected one USA {name} HLE")
        start = source.index(start_marker)
        end = source.index("\n}\n", start) + 3
        body = source[start:end]
        if hashlib.sha256(body.encode()).hexdigest() != digest:
            raise ValueError(f"unexpected USA {name} HLE body")
        wrapper = native_wrapper(name)
        if source[max(0, start-len(wrapper)):start] == wrapper:
            if not source[end:].startswith(END):
                raise ValueError(f"incomplete native {name} guard")
            continue
        if f"PPC_FUNC(GUEST({name}))" in source:
            raise ValueError(f"conflicting native {name} override")
        source = source[:start] + wrapper + body + END + source[end:]
    return source


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_sdk_native_tiling.py SDK_ROOT")
    path = Path(sys.argv[1]) / "runtime/xdk/d3d9.cpp"
    source = path.read_text(encoding="utf-8")
    result = patch(source)
    if patch(result) != result:
        raise ValueError("native tiling patch is not idempotent")
    if result != source:
        path.write_text(result, encoding="utf-8", newline="\n")
    print("[HULK/XEX-TILING] native boundaries precede original USA Clear/Resolve calls")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
