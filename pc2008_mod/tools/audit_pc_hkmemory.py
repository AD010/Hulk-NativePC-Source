#!/usr/bin/env python3
"""Static, dependency-free audit of the original Hulk PC hkMemory hierarchy."""
from __future__ import annotations
import argparse
import hashlib
import json
import struct
from pathlib import Path

EXPECTED_SHA256 = "6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233"
IMAGE_BASE = 0x400000
EXPECTED_CLASSES = {
    0x81B450: (".?AVhkThreadMemory@@", 0x0, [
        0x664150, 0x6641A0, 0x663A50, 0x663D40, 0x6641D0, 0x663FA0, 0x664070,
    ]),
    0x81B99C: (".?AVhkFreeListMemory@@", 0x0, [
        0x667310, 0x6664E0, 0x666640, 0x666460, 0x6665E0,
        0x6667C0, 0x6669B0, 0x6666F0, 0x666AC0, 0x666750,
        0x666260, 0x666B20, 0x666CC0, 0x666280, 0x666240,
        0x666200, 0x4C9D90,
    ]),
    0x81B988: (".?AVhkFreeListMemory@@", 0xA18, [
        0x667300, 0x666190, 0x6661D0,
    ]),
    0x81BA48: (".?AVhkFixedMemoryBlockServer@@", 0x0, [
        0x667330, 0x667510, 0x667350, 0x667370, 0x6673E0,
    ]),
}

class AuditError(RuntimeError):
    pass

class PE32:
    def __init__(self, path: Path):
        self.path = path
        self.data = path.read_bytes()
        if hashlib.sha256(self.data).hexdigest() != EXPECTED_SHA256:
            raise AuditError("input EXE SHA-256 does not match the audited retail image")
        if self.data[:2] != b"MZ":
            raise AuditError("missing DOS MZ header")
        peoff = self.u32off(0x3C)
        if self.data[peoff:peoff+4] != b"PE\0\0":
            raise AuditError("missing PE signature")
        coff = peoff + 4
        machine, nsec, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", self.data, coff)
        if machine != 0x14C:
            raise AuditError(f"expected IMAGE_FILE_MACHINE_I386, got {machine:#x}")
        opt = coff + 20
        if self.u16off(opt) != 0x10B:
            raise AuditError("expected PE32 optional header")
        self.image_base = self.u32off(opt + 28)
        if self.image_base != IMAGE_BASE:
            raise AuditError(f"unexpected image base {self.image_base:#x}")
        sec = opt + opt_size
        self.sections = []
        for i in range(nsec):
            off = sec + i * 40
            name = self.data[off:off+8].rstrip(b"\0").decode("ascii", "replace")
            vsize, va, raw_size, raw_ptr = struct.unpack_from("<IIII", self.data, off+8)
            self.sections.append((name, va, max(vsize, raw_size), raw_ptr, raw_size))

    def u16off(self, off):
        return struct.unpack_from("<H", self.data, off)[0]
    def u32off(self, off):
        return struct.unpack_from("<I", self.data, off)[0]
    def off(self, va):
        rva = va - self.image_base
        for _, sec_va, sec_size, raw_ptr, raw_size in self.sections:
            if sec_va <= rva < sec_va + sec_size:
                delta = rva - sec_va
                if delta >= raw_size:
                    raise AuditError(f"VA {va:#x} maps to zero-fill, not file data")
                result = raw_ptr + delta
                if result >= len(self.data):
                    raise AuditError(f"VA {va:#x} maps outside file")
                return result
        raise AuditError(f"VA {va:#x} is not in a mapped PE section")
    def u32(self, va):
        return self.u32off(self.off(va))
    def bytes_at(self, va, count):
        off = self.off(va)
        return self.data[off:off+count]
    def cstr(self, va, max_len=512):
        off = self.off(va)
        raw = self.data[off:off+max_len].split(b"\0", 1)[0]
        return raw.decode("ascii", "replace")
    def rtti(self, vtable, method_count):
        col = self.u32(vtable - 4)
        sig, offset, cd_offset, type_desc, class_desc = struct.unpack_from("<IIIII", self.data, self.off(col))
        name = self.cstr(type_desc + 8)
        chd_sig, chd_attr, nbase, base_array = struct.unpack_from("<IIII", self.data, self.off(class_desc))
        bases = []
        for i in range(nbase):
            bcd = self.u32(base_array + i * 4)
            td = self.u32(bcd)
            contained = self.u32(bcd + 4)
            mdisp, pdisp, vdisp, attr = struct.unpack_from("<iiiI", self.data, self.off(bcd + 8))
            bases.append({"name": self.cstr(td + 8), "contained": contained,
                          "mdisp": mdisp, "pdisp": pdisp, "vdisp": vdisp,
                          "attributes": attr})
        return {"vtable": hex(vtable), "col": hex(col), "col_signature": sig,
                "subject_offset": offset, "cd_offset": cd_offset,
                "type": name, "class_hierarchy": bases,
                "methods": [self.u32(vtable + i*4) for i in range(method_count)]}

]yúÞªè«yÊ'v+b¢yž²Æ z'ç¢×(Ø­Š‰ëj+çb´Jë¢¹ž²Æ y×Ÿjçb¶–­„ö­†—