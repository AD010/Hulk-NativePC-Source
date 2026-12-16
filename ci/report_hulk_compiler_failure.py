#!/usr/bin/env python3
"""Emit bounded, sanitized compiler failures from a PRIVATE Hulk build log.

Only diagnostic categories and public/SDK *source filenames* are printed.
Never print PPC instructions, generated guest code, XEX bytes or arbitrary
log lines. Designed for the already-existing public Windows workflow.
"""
from __future__ import annotations

import argparse
from collections import Counter
from pathlib import Path
import re

ERROR = re.compile(
    r"(?i)\b(?:fatal error|error C\d{4}|error LNK\d{4}|"
    r"error MSB\d{4}|error:|CMake Error|ValueError:|"
    r"AssertionError:|ModuleNotFoundError:|"
    r"ninja: error|undefined reference)"
)
MSVC = re.compile(r"(?i)\b(?:fatal )?error (C\d{4}|LNK\d{4}|MSB\d{4})\b")
STAGE = re.compile(r"(?i)(?:^|\s)RUN:\s*(.*)")
SOURCE = re.compile(
    r"(?i)([\w.-]+\.(?:cpp|c|h|hpp|py|cmake|ps1))"
)
EXTRA = re.compile(
    r"(?i)\b(?:ValueError|AssertionError|ModuleNotFoundError|"
    r"CMake Error|ninja: error|undefined reference|fatal error|error:)"
)
# A function named sub_XXXXXXXX or a generated guest-source filename must not
# accidentally be published in CI. The standard errors keep only the class,
# compiler error code, and non-proprietary source basename.
PRIVATE = re.compile(r"(?i)(?:sub_[0-9a-f]{8}|[\w]+_recomp\.\d+\.cpp)")
SECRET = re.compile(r"(?i)(?:GH_TOKEN|GITHUB_TOKEN|password|secret|xex|xexp)")



# Only well-known compiler command names and PUBLIC script basenames.
# Never copy a command's arbitrary arguments (they can contain guest paths).
KNOWN_TOOLS = ("python", "cmake", "ninja", "clang++", "clang-cl",
               "git", "rexglue.exe", "powershell.exe", "ctest")
ALLOWED_FAILURE_HINTS = {
    "unrecognized arguments": "invalid-cli-arguments",
    "invalid choice": "invalid-cli-choice",
    "no such file or directory": "missing-file-or-directory",
    "not found": "file-or-tool-not-found",
    "not recognized": "command-not-recognized",
    "unable to": "tool-unable-to",
    "failed to": "tool-reported-failure",
    "access is denied": "filesystem-access-denied",
    "permission denied": "filesystem-permission-denied",
    "unknown argument": "unknown-cli-argument",
    "unknown option": "unknown-cli-option",
    "out of memory": "out-of-memory",
    "no space left on device": "disk-full",
    "invalid syntax": "python-syntax",
    "missing terminating": "unterminated-token",
    "expected expression": "expected-expression",
    "expected identifier": "expected-identifier",
    "expected parameter declarator": "expected-parameter-declarator",
    "expected ')'": "expected-close-paren",
    "no member named": "missing-member",
    "use of undeclared identifier": "undeclared-identifier",
    "no matching function": "no-matching-function",
    "too many arguments": "too-many-arguments",
    "too few arguments": "too-few-arguments",
    "syntaxerror": "python-syntax",
    "could not resolve": "unresolved-dependency",
}


# Unittest case names are from source-only test_*.py and are safe to
# expose. The private compiler log may contain game paths and PPC code:
# NEVER print full failure lines, assertions or tracebacks.
UNITTEST_FAILURE = re.compile(
    r"(?m)^(?:FAIL|ERROR): (test_[A-Za-z0-9_]{3,100}) "
    r"\([A-Za-z0-9_.]{1,128}\)\s*$"
)

def failed_source_tests(log: str, cap: int = 8) -> list[str]:
    names = Counter(UNITTEST_FAILURE.findall(log))
    if not names:
        return ["failing_source_tests=none-identified"]
    return ["failing_source_tests=" + ", ".join(
        f"{name}:{count}" for name, count in names.most_common(cap))]


def stage_report(log: str, cap: int = 8) -> list[str]:
    stages = []
    for line in log.splitlines():
        match = STAGE.search(line)
        if not match:
            continue
        command = match.group(1).strip()
        if not command:
            continue
        tool = next((name for name in KNOWN_TOOLS
                     if re.search(r"(?i)(?:^|[\\/\s])" + re.escape(name) +
                                  r"(?:\s|$)", command)), None)
        if not tool:
            continue
        files = SOURCE.findall(command)
        # Source only: reveal ci/python script filename when it is part of the
        # repository's own CI directory. No paths/command args are printed.
        script = next((name for name in files
                       if name.startswith(("test_", "patch_", "audit_", "repair_",
                                           "check_", "seed_", "run_", "hulk_"))
                       and name.endswith(".py") and not SECRET.search(name)), "")
        label = tool + (" script=" + script if script else "")
        # Three distinct source mutations share a filename. The 21-Nov
        # Windows failure redacted their modes, so an index fix and a mip fix
        # were indistinguishable. Only literal audited mode names are safe.
        if script == "patch_sdk_hulk_xenia_edge.py":
            modes = [mode for mode in ("index-pool", "packed-mip", "spirv-scalar")
                     if re.search(r"(?<![A-Za-z0-9_-])" + re.escape(mode) +
                                  r"(?![A-Za-z0-9_-])", command)]
            if len(modes) == 1:
                label += " mode=" + modes[0]
        stages.append(label)
    if not stages:
        return ["last_commands=unavailable"]
    return ["last_commands=" + " -> ".join(stages[-cap:])]


def hint_report(log: str, cap: int = 12) -> list[str]:
    hints = []
    for line in log.splitlines():
        if not ERROR.search(line):
            continue
        lower = line.lower()
        hints.extend(name for needle, name in ALLOWED_FAILURE_HINTS.items()
                     if needle in lower)
    counts = Counter(hints)
    return ["error_hints=" + ", ".join(
        f"{name}:{count}" for name, count in counts.most_common(cap)
    )] if counts else ["error_hints=unclassified"]


def summarize(text: str, cap: int = 16) -> list[str]:
    lines = text.splitlines()
    matches = []
    for line in lines:
        if not ERROR.search(line):
            continue
        codes = MSVC.findall(line)
        if codes:
            category = codes[-1].upper()
        else:
            found = EXTRA.search(line)
            category = found.group(0).lower() if found else "unknown compiler failure"
        source = SOURCE.findall(line)
        safe = [name for name in source
                if not PRIVATE.search(name) and not SECRET.search(name)
                and not name.lower().endswith((".xex", ".xexp"))]
        basename = safe[0] if safe else "source-unavailable"
        matches.append(f"{category} [{basename}]")
    if not matches:
        return ["No classified compiler errors; inspect private diagnostics"]
    unique = Counter(matches)
    result = [f"{name} count={n}" for name, n in unique.most_common(cap)]
    result.append(f"classified_error_lines={len(matches)}")
    return result



# Only locations in checked-in public native_port/src or ci files. Never
# publish generated PPC paths, source text, diagnostic message or arguments.
PUBLIC_LOCATION = re.compile(
    r"(?i)(?:^|[\\/])(?:native_port[\\/]src|ci)[\\/]"
    # Permit tracked nested source folders, while exposing only a basename.
    r"(?:[\w.-]+[\\/])*([\w.-]+\.(?:cpp|c|h|hpp|py))"
    r"(?::(\d{1,6})(?::\d{1,6})?|\((\d{1,6})(?:,\d{1,6})?\))"
)

PUBLIC_TRACEBACK_FRAME = re.compile(
    r"""(?i)\bFile\s+["'](?:[^"']*[\\/])?(?:native_port[\\/](?:src)|ci)[\\/](?:[\w.-]+[\\/])*([\w.-]+\.(?:cpp|c|h|hpp|py))["'],\s*line\s+(\d+)\b"""
)


def public_error_locations(log: str, cap: int = 16) -> list[str]:
    locations = Counter()
    lines = log.splitlines()
    traceback_start: int | None = None
    for index, line in enumerate(lines):
        if "Traceback (most recent call last):" in line:
            traceback_start = index
            continue
        if not ERROR.search(line):
            continue
        match = PUBLIC_LOCATION.search(line)
        if match:
            name, clang_line, msvc_line = match.groups()
            line_number = clang_line or msvc_line
        else:
            # Python AssertionError/ValueError lines do not repeat their
            # source path. Associate the failure with the innermost frame
            # in the active traceback, but publish only a whitelisted
            # repository basename and line number.
            name = line_number = None
            if traceback_start is not None:
                for frame in reversed(lines[traceback_start + 1:index]):
                    frame_match = PUBLIC_TRACEBACK_FRAME.search(frame)
                    if frame_match:
                        name, line_number = frame_match.groups()
                        break
                traceback_start = None
            if not name:
                continue
        if PRIVATE.search(name) or SECRET.search(name):
            continue
        locations[f"{name}:{line_number}"] += 1
    return ["public_error_location=" + name + f" count={n}"
            for name, n in locations.most_common(cap)]

CPU_REJECT = re.compile(
    r"^\\[HULK/CPU-REJECT\\] ([A-Za-z0-9_./-]{1,240}) ([-A-Za-z0-9_./+]+)$"
)


def cpu_baseline_rejections(log: str, cap: int = 16) -> list[str]:
    findings = Counter()
    for line in log.splitlines():
        match = CPU_REJECT.fullmatch(line.strip())
        if not match:
            continue
        source, flag = match.groups()
        if source.startswith("/") or ".." in source.split("/"):
            source = "source-path-unavailable"
        findings[f"{source} {flag}"] += 1
    return ["cpu_baseline_reject=" + item + f" count={count}"
            for item, count in findings.most_common(cap)]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    # Large build logs are fine; output is capped. Not a log redistributor.
    log = args.log.read_text(encoding="utf-8-sig", errors="replace")
    for item in (summarize(log) + stage_report(log) + hint_report(log) +
                 cpu_baseline_rejections(log) + failed_source_tests(log) +
                 public_error_locations(log)):
        print("[HULK/PRIVATE-COMPILER/REDACTED]", item)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
