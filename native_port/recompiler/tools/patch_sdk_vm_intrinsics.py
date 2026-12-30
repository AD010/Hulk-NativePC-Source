#!/usr/bin/env python3
"""Keep pinned XEXRecomp VMX helpers compatible with the x86-64/SSE2 floor."""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path

UPSTREAM_BLOB = "324d01d5b9aefbff32dcd31982b55ab02cc06274"
HEADER_RELATIVE = Path("runtime/cpu/ppc_vmx.h")

INCLUDE_OLD = "#pragma once\n"
INCLUDE_NEW = "#pragma once\n\n#include <cmath>\n"

PSHUFB_OLD = """inline PPCVec ppc_pshufb(PPCVec v, PPCVec idx) {
    return (PPCVec)__builtin_ia32_pshufb128((PPCc8x16)v, (PPCc8x16)idx);
}"""
PSHUFB_NEW = """inline PPCVec ppc_pshufb(PPCVec v, PPCVec idx) {
    // Intel PSHUFB semantics expressed in scalar code so the guest's VMX
    // byte permutes do not raise the host CPU requirement above x86-64/SSE2.
    PPCVec result{};
    for (uint32_t i = 0; i < 16; ++i) {
        const uint8_t control = idx[i];
        result[i] = (control & 0x80u) ? 0u : v[control & 0x0fu];
    }
    return result;
}"""

VPERM_OLD = """inline PPCVec ppc_vperm(PPCVec a, PPCVec b, PPCVec c) {
    PPCVec idx = ~c & uint8_t(15);
    PPCVec from_b = (PPCVec)(PPC_V(PPCu16x8, c) << 3);  // bit 4 to bit 7, the blend selector
    return (PPCVec)__builtin_ia32_pblendvb128((PPCc8x16)ppc_pshufb(a, idx), (PPCc8x16)ppc_pshufb(b, idx),
                                              (PPCc8x16)from_b);
}"""
VPERM_NEW = """inline PPCVec ppc_vperm(PPCVec a, PPCVec b, PPCVec c) {
    PPCVec idx = ~c & uint8_t(15);
    PPCVec from_b = (PPCVec)(PPC_V(PPCu16x8, c) << 3);  // bit 4 to bit 7, the blend selector
    const PPCVec from_a_bytes = ppc_pshufb(a, idx);
    const PPCVec from_b_bytes = ppc_pshufb(b, idx);
    PPCVec result{};
    for (uint32_t i = 0; i < 16; ++i) {
        result[i] = (from_b[i] & 0x80u) ? from_b_bytes[i] : from_a_bytes[i];
    }
    return result;
}"""

ROUND_OLD = """// rounding modes of roundps: nearest 0, down 1, up 2, toward zero 3; 8 keeps it quiet
inline PPCVec ppc_vrfin(PPCVec b) { return (PPCVec)__builtin_ia32_roundps((PPCf32x4)b, 8); }
inline PPCVec ppc_vrfim(PPCVec b) { return (PPCVec)__builtin_ia32_roundps((PPCf32x4)b, 9); }
inline PPCVec ppc_vrfip(PPCVec b) { return (PPCVec)__builtin_ia32_roundps((PPCf32x4)b, 10); }
inline PPCVec ppc_vrfiz(PPCVec b) { return (PPCVec)__builtin_ia32_roundps((PPCf32x4)b, 11); }"""
ROUND_NEW = """// Match roundps's fixed modes without requiring its SSE4.1 instruction.
inline float ppc_round_nearest_even(float value) {
    // The pinned freestanding <cmath> deliberately exposes these predicates,
    // but not std::isfinite/std::copysign.
    if (std::isnan(value) || std::isinf(value) || value == 0.0f) return value;
    const float lower = std::floor(value);
    const float fraction = value - lower;
    if (fraction < 0.5f) return lower;
    if (fraction > 0.5f) return lower + 1.0f;
    const float rounded = std::fmod(lower, 2.0f) == 0.0f ? lower : lower + 1.0f;
    if (rounded == 0.0f) return std::signbit(value) ? -0.0f : 0.0f;
    return rounded;
}
inline PPCf32x4 ppc_round_ps(PPCf32x4 value, uint32_t mode) {
    PPCf32x4 result;
    for (uint32_t i = 0; i < 4; ++i) {
        switch (mode) {
            case 0: result[i] = ppc_round_nearest_even(value[i]); break;
            case 1: result[i] = std::floor(value[i]); break;
            case 2: result[i] = std::ceil(value[i]); break;
            case 3: result[i] = std::trunc(value[i]); break;
            default: result[i] = value[i]; break;
        }
    }
    return result;
}
inline PPCVec ppc_vrfin(PPCVec b) { return (PPCVec)ppc_round_ps((PPCf32x4)b, 0); }
inline PPCVec ppc_vrfim(PPCVec b) { return (PPCVec)ppc_round_ps((PPCf32x4)b, 1); }
inline PPCVec ppc_vrfip(PPCVec b) { return (PPCVec)ppc_round_ps((PPCf32x4)b, 2); }
inline PPCVec ppc_vrfiz(PPCVec b) { return (PPCVec)ppc_round_ps((PPCf32x4)b, 3); }"""

PACK_OLD = """inline PPCVec ppc_vpkswus(PPCVec a, PPCVec b) {
    return (PPCVec)__builtin_ia32_packusdw128((PPCs32x4)b, (PPCs32x4)a);
}
inline PPCVec ppc_vpkuwus(PPCVec a, PPCVec b) {
    PPCu32x4 x = __builtin_elementwise_min((PPCu32x4)a, PPCu32x4{} + 65535);
    PPCu32x4 y = __builtin_elementwise_min((PPCu32x4)b, PPCu32x4{} + 65535);
    return (PPCVec)__builtin_ia32_packusdw128((PPCs32x4)y, (PPCs32x4)x);
}"""
PACK_NEW = """inline PPCVec ppc_vpkswus(PPCVec a, PPCVec b) {
    const PPCs32x4 x = (PPCs32x4)a;
    const PPCs32x4 y = (PPCs32x4)b;
    PPCu16x8 result;
    for (uint32_t i = 0; i < 4; ++i) {
        const int32_t low = y[i];
        const int32_t high = x[i];
        result[i] = low <= 0 ? 0u : (low >= 65535 ? 65535u : uint16_t(low));
        result[i + 4] = high <= 0 ? 0u : (high >= 65535 ? 65535u : uint16_t(high));
    }
    return (PPCVec)result;
}
inline PPCVec ppc_vpkuwus(PPCVec a, PPCVec b) {
    const PPCu32x4 x = (PPCu32x4)a;
    const PPCu32x4 y = (PPCu32x4)b;
    PPCu16x8 result;
    for (uint32_t i = 0; i < 4; ++i) {
        result[i] = uint16_t(y[i] > 65535u ? 65535u : y[i]);
        result[i + 4] = uint16_t(x[i] > 65535u ? 65535u : x[i]);
    }
    return (PPCVec)result;
}"""

DOT_OLD = """inline PPCVec ppc_vmsum3fp(PPCVec a, PPCVec b) { return (PPCVec)__builtin_ia32_dpps((PPCf32x4)a, (PPCf32x4)b, 0xEF); }
inline PPCVec ppc_vmsum4fp(PPCVec a, PPCVec b) { return (PPCVec)__builtin_ia32_dpps((PPCf32x4)a, (PPCf32x4)b, 0xFF); }"""
DOT_NEW = """inline PPCVec ppc_vmsum3fp(PPCVec a, PPCVec b) {
    const PPCf32x4 x = (PPCf32x4)a;
    const PPCf32x4 y = (PPCf32x4)b;
    const float p1 = x[1] * y[1];
    const float p2 = x[2] * y[2];
    const float p3 = x[3] * y[3];
    // DPPS reduces adjacent product pairs before adding the two pair sums.
    const float sum = p1 + (p2 + p3);
    return (PPCVec)PPCf32x4{sum, sum, sum, sum};
}
inline PPCVec ppc_vmsum4fp(PPCVec a, PPCVec b) {
    const PPCf32x4 x = (PPCf32x4)a;
    const PPCf32x4 y = (PPCf32x4)b;
    const float p0 = x[0] * y[0];
    const float p1 = x[1] * y[1];
    const float p2 = x[2] * y[2];
    const float p3 = x[3] * y[3];
    // Preserve DPPS's pairwise reduction order; reassociation changes results
    // for cancellation-heavy inputs even when the mathematical sum is equal.
    const float sum = (p0 + p1) + (p2 + p3);
    return (PPCVec)PPCf32x4{sum, sum, sum, sum};
}"""

PAIRS = (
    (PSHUFB_OLD, PSHUFB_NEW),
    (VPERM_OLD, VPERM_NEW),
    (ROUND_OLD, ROUND_NEW),
    (PACK_OLD, PACK_NEW),
    (DOT_OLD, DOT_NEW),
)
BANNED = (
    "__builtin_ia32_pshufb128",
    "__builtin_ia32_pblendvb128",
    "__builtin_ia32_roundps",
    "__builtin_ia32_packusdw128",
    "__builtin_ia32_dpps",
)


def git_blob_sha(source: str) -> str:
    data = source.encode("utf-8")
    header = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(header + data).hexdigest()


def patch_source(source: str) -> str:
    original = source
    if original.count(INCLUDE_NEW) == 1:
        original = original.replace(INCLUDE_NEW, INCLUDE_OLD, 1)
    elif original.count(INCLUDE_OLD) != 1:
        raise ValueError("ppc_vmx.h include anchor mismatch")
    for old, new in reversed(PAIRS):
        if original.count(new) == 1:
            original = original.replace(new, old, 1)
        elif original.count(old) != 1:
            raise ValueError("ppc_vmx.h VMX intrinsic anchor mismatch")
    actual = git_blob_sha(original)
    if actual != UPSTREAM_BLOB:
        raise ValueError(f"Pinned XEXRecomp ppc_vmx.h mismatch: {actual} != {UPSTREAM_BLOB}")

    patched = original.replace(INCLUDE_OLD, INCLUDE_NEW, 1)
    for old, new in PAIRS:
        if patched.count(old) != 1:
            raise ValueError("ppc_vmx.h exact replacement anchor is missing or duplicated")
        patched = patched.replace(old, new, 1)
    if any(token in patched for token in BANNED):
        raise ValueError("unsupported x86 SIMD builtin remains in ppc_vmx.h")
    return patched


def patch_sdk(sdk_root: Path) -> None:
    path = sdk_root / HEADER_RELATIVE
    if not path.is_file():
        raise FileNotFoundError(f"Pinned SDK VMX header is missing: {path}")
    source = path.read_text(encoding="utf-8")
    result = patch_source(source)
    if result != source:
        path.write_text(result, encoding="utf-8", newline="\n")
    if patch_source(result) != result:
        raise ValueError("VMX compatibility patch is not idempotent")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_sdk_vm_intrinsics.py <pinned-sdk-root>")
    patch_sdk(Path(sys.argv[1]))
    print("Pinned XEXRecomp VMX helpers use x86-64/SSE2-compatible operations")
