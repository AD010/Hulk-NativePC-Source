#!/usr/bin/env python3
"""Reject an accidental mandatory AVX baseline in Hulk/SDK/NativeX/Diligent.
Compiler command audit, not a proof of arbitrary inline asm or binary dispatch.
Architecture-specific third-party sources (e.g. FFmpeg) can be dispatched at
runtime and are deliberately excluded, but must be audited separately.
"""
import argparse
import json
import re
from pathlib import Path

BASELINE = "-march=x86-64 -mssse3 -msse4.1 -mno-avx -mno-avx2"
ALLOWED_ARCH = {"x86-64", "x86-64-v2", "x86-64-v1"}
# clang-cl may forward GNU flags through /clang:, and -Xclang may
# bypass the driver architecture switches. Match actual feature enables,
# not -mno-avx or the disabled -target-feature -avx form.
UNSAFE = re.compile(r"(?<![\w-])(?:-m(?:avx[\w.-]*|fma4?|f16c|xop|bmi2?|amx[\w.-]*)|[/\-]arch:AVX[\w.-]*)(?=[\s\"']|$)", re.I)
MARCH = re.compile(r"(?<![\w-])-(?:march|mcpu)(?:=|[\"']?\s+)[\"']?([^\s\"']+)", re.I)
CC1_CPU = re.compile(r"(?<![\w-])-target-cpu(?:=|[\"']?\s+)(?:[\"']?-Xclang[\"']?\s+)?[\"']?([^\s\"']+)", re.I)
CC1_FEATURE = re.compile(r"(?<![\w-])-target-feature(?:=|[\"']?\s+)(?:[\"']?-Xclang[\"']?\s+)?[\"']?\+(?:avx[\w.-]*|fma4?|f16c|xop|bmi2?|amx[\w.-]*)(?=[\s\"']|$)", re.I)
THIRD_PARTY = re.compile(r"/(?:thirdparty|third_party|extern|external|_deps|deps|vendor)/", re.I)

AVX2_ONLY = re.compile(r"(?<![\w-])(?:-mavx2|/arch:AVX2)(?=[\s\"']|$)", re.I)

def audit_details(entries, root, allow_diligent_avx2=False):
    root = root.replace("\\", "/").rstrip("/").lower() + "/"
    failures = []
    audited = 0
    for entry in entries:
        file = entry["file"].replace("\\", "/").lower()
        if not file.startswith(root):
            continue
        rel = file[len(root):]
        if THIRD_PARTY.search("/" + rel) and "/diligent-core/" not in "/" + rel:
            continue
        if not rel.endswith((".c", ".cc", ".cpp", ".cxx")):
            continue
        command = " ".join(entry.get("arguments", [])) or entry.get("command", "")
        if allow_diligent_avx2 and "/diligent-core/" in "/" + rel:
            command = AVX2_ONLY.sub("", command)
        audited += 1
        bad = UNSAFE.search(command) or CC1_FEATURE.search(command)
        arch = [x for x in MARCH.findall(command) + CC1_CPU.findall(command)
                if x.lower() not in ALLOWED_ARCH]
        if bad or arch:
            flag = bad.group(0) if bad else "-march=" + arch[0]
            # Emit only a repo-relative path and offending switch.
            # Collapse generated guest PPC paths to avoid leaking symbols.
            if ("/generated/" in "/" + rel or
                    re.search(r"(?:^|/)ppc_recomp\.\d+\.cpp$", rel) or
                    re.search(r"(?:^|/)sub_[0-9a-f]{8}", rel)):
                rel = "generated-guest-source"
            failures.append((rel, flag))
    if not audited:
        raise ValueError("No first-party C/C++ compilation commands inspected")
    return audited, failures


def audit(entries, root, allow_diligent_avx2=False):
    audited, details = audit_details(entries, root, allow_diligent_avx2)
    return audited, [flag for _, flag in details]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("database", type=Path)
    p.add_argument("root", type=Path)
    p.add_argument("--allow-diligent-avx2", action="store_true",
                    help="allow only AVX2 in DiligentCore translation units")
    a = p.parse_args()
    n, failures = audit_details(
        json.loads(a.database.read_text(encoding="utf-8")),
        str(a.root.resolve()), allow_diligent_avx2=a.allow_diligent_avx2)
    print(f"[HULK/CPU] inspected {n} C/C++ compilation commands, incompatible={len(failures)}")
    if failures:
        for source, flag in failures[:64]:
            print(f"[HULK/CPU-REJECT] {source} {flag}")
        raise SystemExit("Mandatory AVX-class architecture flags in first-party build: " +
                         ", ".join(sorted({flag for _, flag in failures})))

if __name__ == "__main__":
    main()
