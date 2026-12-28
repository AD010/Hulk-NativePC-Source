#!/usr/bin/env python3
"""Run an isolated Windows QA phase; keep raw game-derived logs private."""
import argparse
from pathlib import Path
import re
import subprocess
import sys

# Only emit compiler diagnostics whose primary source is hand-authored
# runtime/tool code. No compiler command lines, source excerpts, notes,
# generated symbols, generated source or private game paths are printed.
SOURCE = re.compile(
    r"(?i)(?:^|[\\/])(?P<path>(?:runtime|tools[\\/]recomp|tools[\\/]symbols|src[\\/]game|src[\\/]common)"
    r"[\\/][A-Za-z0-9_.\\/-]+\.(?:cpp|cc|c|h|hpp)):(?P<line>\d+):(?P<col>\d+):\s*(?P<kind>fatal error|error):\s*(?P<msg>.*)$"
)
# Messages must be source/compiler API diagnostics, not arbitrary stderr.
# Limit to single lines and reject references to generated/game content.
MESSAGE = re.compile(
    r"(?i)^(?:use of undeclared identifier|no member named|no matching function|no viable|"
    r"cannot initialize|cannot assign|cannot convert|cannot bind|incompatible|"
    r"invalid (?:operands|conversion|application|use)|expected |"
    r"unknown type name|redefinition of|conflicting types|too (?:few|many) arguments|"
    r"call to .* is ambiguous|non-constant-expression|static assertion failed|"
    r"'[^']+' file not found|variable .* is uninitialized|"
    r"out-of-line definition|member reference|return type|expression is not assignable|"
    r"implicit instantiation|incomplete type|not a member|"
    r"cannot form|does not refer to|explicit specialization|template argument|"
    r"unable to resolve|cannot take|default argument)"
)
PRIVATE = re.compile(r"(?i)generated[/\\]|assets[/\\]|default\.xex|ppc_recomp\.\d+|__imp__sub_[0-9a-f]+|\bsub_[0-9a-f]{8}\b|https?://|token|password|[A-Z]:[\\/]|[\x00-\x1f]")

def diagnostics(log):
    emitted = set()
    for line in log.splitlines():
        match = SOURCE.search(line)
        if not match:
            continue
        # A relative public suffix by itself is insufficient if the
        # preceding path points into generated or private directories.
        full_path = line[:match.end('path')].replace('\\', '/').lower()
        components = full_path.split('/')
        if any(part in ('generated', 'assets', 'private-codegen-probe', '..') for part in components):
            continue
        path = match['path'].replace('\\', '/')
        message = match['msg'].strip()
        if not MESSAGE.match(message) or PRIVATE.search(message) or len(message) > 400:
            message = 'compiler diagnostic withheld; see private log'
        record = f"{path}:{match['line']}:{match['col']}: {match['kind']}: {message}"
        if record not in emitted:
            emitted.add(record)
            yield record
        if len(emitted) >= 30:
            break


def configure_diagnostics(log):
    """Emit only a bounded, redacted summary of a CMake configure failure."""
    lines = log.splitlines()
    triggers = re.compile(
        r"(?i)CMake (?:Error|Warning)|Could NOT find|Could not find|"
        r"No CMAKE_[A-Z0-9_]+|unknown CMake command|"
        r"No such file or directory|is not a directory|"
        r"ninja: error:|FAILED:|fatal error:|error:"
    )
    path = re.compile(r"(?i)(?:[A-Z]:\\\\|/)[^\\s:]+")
    private = re.compile(
        r"(?i)default\\.xex|assets[/\\\\]|generated[/\\\\]|"
        r"ppc_recomp\\.\\d+|__imp__sub_[0-9a-f]+|\\bsub_[0-9a-f]{8}\\b|"
        r"https?://|token|password|[0-9a-f]{16,}"
    )
    emitted = []
    seen = set()
    for i, line in enumerate(lines):
        if not triggers.search(line):
            continue
        # Include a short continuation so CMake's multi-line error explains
        # the cause, but never dump arbitrary build output or source excerpts.
        for candidate in lines[i:min(i + 5, len(lines))]:
            clean = candidate.strip()
            if not clean:
                break
            clean = path.sub("[runner-path]", clean)
            clean = private.sub("[private-value]", clean)
            clean = re.sub(r"(?i)(?:[A-Z]:[\\\\][^ ]+|/[A-Za-z0-9_./-]+)", "[path]", clean)
            clean = clean[:320]
            if clean and clean not in seen:
                seen.add(clean)
                emitted.append(clean)
            if len(emitted) >= 24:
                return emitted
    return emitted

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--phase', required=True, choices=('configure','scanner','recompiler','codegen','host','game-dll'))
    p.add_argument('--log', required=True, type=Path)
    p.add_argument('command', nargs=argparse.REMAINDER)
    a = p.parse_args()
    cmd = a.command[1:] if a.command[:1] == ['--'] else a.command
    if not cmd:
        p.error('missing command')
    a.log.parent.mkdir(parents=True, exist_ok=True)
    print(f'XEXRecomp QA phase: {a.phase}', flush=True)
    with a.log.open('ab') as stream:
        stream.write(f'\n===== {a.phase} =====\n'.encode())
        stream.flush()
        begin = stream.tell()
        result = subprocess.run(cmd, stdout=stream, stderr=subprocess.STDOUT, check=False)
        stream.write(f'\n===== {a.phase}: exit {result.returncode} =====\n'.encode())
    if result.returncode:
        with a.log.open('rb') as stream:
            stream.seek(begin)
            data = stream.read().decode('utf-8', errors='replace')
        records = configure_diagnostics(data) if a.phase == 'configure' else list(diagnostics(data))
        for record in records:
            print(record, flush=True)
        print(f'FAILED PHASE={a.phase}; exit={result.returncode}; sanitized diagnostics={len(records)}', flush=True)
    else:
        print(f'PASSED PHASE={a.phase}', flush=True)
    return result.returncode

if __name__ == '__main__':
    sys.exit(main())
