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
        prefix = line[:match.start()]
        if PRIVATE.search(prefix.replace('\\', '/')) and (
                'generated/' in prefix.lower().replace('\\', '/') or
                'assets/' in prefix.lower().replace('\\', '/')):
            continue
        path = match['path'].replace('\\', '/')
        if '..' in path.split('/'):
            continue
        message = match['msg'].strip()
        if not MESSAGE.match(message) or PRIVATE.search(message) or len(message) > 400:
            message = 'compiler diagnostic withheld; see private log'
        record = f"{path}:{match['line']}:{match['col']}: {match['kind']}: {message}"
        if record not in emitted:
            emitted.add(record)
            yield record
        if len(emitted) >= 30:
            break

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
        count = 0
        for record in diagnostics(data):
            print(record, flush=True)
            count += 1
        print(f'FAILED PHASE={a.phase}; exit={result.returncode}; public-source diagnostics={count}', flush=True)
    else:
        print(f'PASSED PHASE={a.phase}', flush=True)
    return result.returncode

if __name__ == '__main__':
    sys.exit(main())
