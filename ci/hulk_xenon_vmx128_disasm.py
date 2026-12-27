#!/usr/bin/env python3
"""Read-only Xenon VMX128 disassembler for flat guest memory images.

Xenon VMX128 opcode masks and operand layouts follow Xenia's public PPC
instruction metadata (BSD-3-Clause): https://github.com/xenia-project/xenia.
Ordinary PPC instructions are decoded by optional Capstone 5.x support.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

try:
    from capstone import Cs, CS_ARCH_PPC, CS_MODE_BIG_ENDIAN, CS_MODE_64
except ImportError as error:
    Cs = None
    CS_ARCH_PPC = CS_MODE_BIG_ENDIAN = CS_MODE_64 = None
    _CAPSTONE_IMPORT_ERROR = error
else:
    _CAPSTONE_IMPORT_ERROR = None

BASE = 0x82000000
MASKS = {
    "VX128": 0xFC000000 | 0x3D0,
    "VX128_1": 0xFC000000 | 0x7F3,
    "VX128_2": 0xFC000000 | 0x210,
    "VX128_P": 0xFC000000 | 0x630,
}
# The four encodings below are the VMX128 instructions used by the recovered
# 0x8252CD00 function. Additional common encodings are included for reuse.
OPS = (
    ("lvx128", 0x100000C3, "VX128_1"),
    ("stvx128", 0x100001C3, "VX128_1"),
    ("vaddfp128", 0x14000010, "VX128"),
    ("vand128", 0x14000210, "VX128"),
    ("vor128", 0x140002D0, "VX128"),
    ("vsubfp128", 0x14000050, "VX128"),
    ("vmulfp128", 0x14000090, "VX128"),
    ("vxor128", 0x14000310, "VX128"),
    ("vperm128", 0x14000000, "VX128_2"),
    ("vpermwi128", 0x18000210, "VX128_P"),
)
LEGACY_XOPS = {0x7C00040E: "lvlx"}


def field(word: int, first: int, last: int) -> int:
    """Extract IBM-numbered PowerPC instruction bits [first:last]."""
    return (word >> (31 - last)) & ((1 << (last - first + 1)) - 1)


def vector_registers(word: int) -> tuple[int, int, int]:
    vd = field(word, 6, 10) | (field(word, 28, 29) << 5)
    va = field(word, 11, 15) | (field(word, 26, 26) << 5) | (field(word, 21, 21) << 6)
    vb = field(word, 16, 20) | (field(word, 30, 31) << 5)
    return vd, va, vb


def decode_vmx128(word: int) -> str | None:
    # Capstone 5.x currently misses this classic Altivec X-form encoding.
    xop = word & 0xFC0007FE
    if xop in LEGACY_XOPS:
        return (
            f"{LEGACY_XOPS[xop]:<14} v{field(word, 6, 10)}, "
            f"r{field(word, 11, 15)}, r{field(word, 16, 20)} ; {word:08x} [X]"
        )

    hits = [(name, fmt) for name, opcode, fmt in OPS
            if (word & MASKS[fmt]) == opcode]
    if not hits:
        return None
    if len(hits) != 1:
        raise ValueError(f"ambiguous VMX128 opcode {word:08x}: {hits}")

    name, fmt = hits[0]
    if fmt == "VX128_1":
        vd = field(word, 6, 10) | (field(word, 28, 29) << 5)
        operands = f"vr{vd}, r{field(word, 11, 15)}, r{field(word, 16, 20)}"
    elif fmt == "VX128":
        vd, va, vb = vector_registers(word)
        operands = f"vr{vd}, vr{va}, vr{vb}"
    elif fmt == "VX128_2":
        vd, va, vb = vector_registers(word)
        operands = f"vr{vd}, vr{va}, vr{vb}, {field(word, 23, 25)}"
    elif fmt == "VX128_P":
        vd = field(word, 6, 10) | (field(word, 28, 29) << 5)
        vb = field(word, 16, 20) | (field(word, 30, 31) << 5)
        # The 8-bit/11-bit permutation selector is split across the word.
        perm = field(word, 11, 15) | (field(word, 23, 25) << 5)
        operands = f"vr{vd}, vr{vb}, 0x{perm:03x}"
    else:
        raise AssertionError(fmt)
    return f"{name:<14} {operands:<34} ; {word:08x} [{fmt}]"


def disassemble(data: bytes, start: int, end: int, base: int = BASE) -> list[str]:
    """Disassemble [start, end) from a flat image mapped at guest address base."""
    if (start | end | base) & 3 or not (base <= start < end <= base + len(data)):
        raise ValueError("unaligned or out-of-image guest address range")
    if Cs is None:
        raise RuntimeError("Capstone is required for ordinary PPC instructions") from _CAPSTONE_IMPORT_ERROR

    capstone = Cs(CS_ARCH_PPC, CS_MODE_BIG_ENDIAN | CS_MODE_64)
    rows = []
    for address in range(start, end, 4):
        offset = address - base
        word = struct.unpack_from(">I", data, offset)[0]
        decoded = decode_vmx128(word)
        if decoded is None:
            insn = next(capstone.disasm(data[offset:offset + 4], address, 1), None)
            if insn and insn.size == 4:
                decoded = f"{insn.mnemonic:<14} {insn.op_str:<34} ; {word:08x}"
            else:
                decoded = f".long          0x{word:08x} ; undecoded"
        rows.append(f"{address:08x}  {decoded}")
    return rows


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", required=True, help="flat big-endian PPC image")
    parser.add_argument("--base", type=lambda x: int(x, 0), default=BASE,
                        help="guest address mapped at file offset zero (default 0x82000000)")
    parser.add_argument("--start", required=True, type=lambda x: int(x, 0),
                        help="first guest instruction address, inclusive")
    parser.add_argument("--end", required=True, type=lambda x: int(x, 0),
                        help="end guest instruction address, exclusive")
    parser.add_argument("--output", help="optional UTF-8 output file; defaults to stdout")
    args = parser.parse_args()

    rows = disassemble(Path(args.image).read_bytes(), args.start, args.end, args.base)
    text = "\n".join(rows) + "\n"
    if args.output:
        output = Path(args.output)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(text, encoding="utf-8")
        print(f"output={output}")
    else:
        print(text, end="")

    vmx_count = sum("[VX128" in row for row in rows)
    altivec_count = sum("[X]" in row for row in rows)
    unresolved = sum("undecoded" in row for row in rows)
    print(
        f"instructions={len(rows)} vmx128={vmx_count} "
        f"altivec_x={altivec_count} unresolved={unresolved}",
        file=sys.stderr,
    )
    return 0 if unresolved == 0 else 2


if __name__ == "__main__":
    raise SystemExit(main())
