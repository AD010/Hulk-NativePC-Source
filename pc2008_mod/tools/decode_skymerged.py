#!/usr/bin/env python3
"""Decode the exact USA EISkyMerged source object; no runtime class synthesis."""
import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path

SOURCE_SHA = "1e0f0cbe92185d1ccf48cabfb72efd01abd73c5b9443ed58ab881eed15a371a6"

def decode(raw):
    if hashlib.sha256(raw).hexdigest() != SOURCE_SHA:
        raise ValueError("unexpected EISkyMerged source identity")
    if raw[:26] != b"skymerged\0" + bytes.fromhex("3688669c") + b"EISkyMerged\0":
        raise ValueError("class identity")
    if raw[26:32] != bytes.fromhex("bb00000000bb"):
        raise ValueError("property header")
    count, length = struct.unpack_from(">II", raw, 32)
    names = raw[40:40+length].split(b"\0")
    if names[-1] or len(names) != count+1 or len(set(names[:-1])) != count:
        raise ValueError("name table")
    p = 40+length
    rows = []
    for name in names[:-1]:
        if raw[p] != 0xbb:
            raise ValueError("property marker")
        key, reserved = struct.unpack_from(">II", raw, p+1)
        if key != zlib.crc32(name.upper()) or reserved:
            raise ValueError("property identity")
        kind = chr(raw[p+9])
        p += 10
        if kind == "f":
            value = struct.unpack_from(">f", raw, p)[0]
            p += 4
        elif kind == "u":
            value = struct.unpack_from(">II", raw, p)
            p += 8
        elif kind == "b":
            value = raw[p]
            p += 1
            if value not in (0, 1):
                raise ValueError("boolean")
        elif kind == "d":
            ident = struct.unpack_from(">I", raw, p)[0]
            p += 4
            end = raw.index(0, p)
            path = raw[p:end].decode("ascii")
            p = end+1
            flag = struct.unpack_from(">I", raw, p)[0]
            p += 4
            value = {"id": f"{ident:08x}", "path": path, "flag": flag}
        else:
            raise ValueError("unknown property type")
        if raw[p] != 0xbb or struct.unpack_from(">I",raw,p+1)[0] != len(name)+1:
            raise ValueError("property trailer")
        p += 5
        rows.append({"name":name.decode("ascii"),"key":f"{key:08x}","type":kind,"value":value})
    if raw[p:] != b"\xbb" + bytes(12):
        raise ValueError("object trailer")
    return rows

if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("record", type=Path)
    ap.add_argument("out", type=Path)
    args = ap.parse_args()
    rows = decode(args.record.read_bytes())
    with args.out.open("x", encoding="utf-8") as f:
        json.dump({"class":"EISkyMerged","source_sha256":SOURCE_SHA,
                   "properties":rows,"runtime_verified":False},f,indent=2)
        f.write("\n")
