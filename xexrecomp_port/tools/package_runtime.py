#!/usr/bin/env python3
"""Build a private first-launch NativePC runtime ZIP from an actual Windows build."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile


def package(build, crt, project, output, revision):
    if not re.fullmatch(r'[0-9a-f]{40}', revision):
        raise ValueError('Expected exact source commit SHA')
    files = {}
    def add(name, path):
        if name in files or not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
            raise ValueError(f'Missing, duplicate or invalid runtime member: {name}')
        files[name] = path
    for name in ('HulkXexNative.exe', 'dxcompiler.dll', 'dxil.dll', 'FFmpeg-LICENSE.txt'):
        add(name, build / name)
    for pattern in ('avcodec-*.dll', 'avutil-*.dll', 'swresample-*.dll'):
        matches = sorted(build.glob(pattern))
        if len(matches) != 1:
            raise ValueError(f'Expected exactly one {pattern}')
        add(matches[0].name, matches[0])
    for name in ('clang.exe', 'lld-link.exe', 'xex_recomp.exe', 'LLVM-LICENSE.txt',
                 'HulkXexNative.lib', 'config/game.toml', 'config/game.overrides',
                 'config/game.stubs', 'xdk/6534/layout.toml'):
        add('compiler/' + name, build / 'compiler' / name)
    for name in ('ppc_ops.h', 'ppc_vmx.h', 'ppc_context.h'):
        add('compiler/include/cpu/' + name, build / 'compiler/include/cpu' / name)
    free = sorted((build / 'compiler/include/freestanding').iterdir())
    if not free:
        raise ValueError('Missing freestanding headers')
    for p in free:
        add('compiler/include/freestanding/' + p.name, p)
    for name in ('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'):
        add(name, crt / name)
        add('compiler/' + name, crt / name)
    add('LICENSE.upstream.txt', project / 'LICENSE.upstream.txt')
    add('NATIVEPC-RUNTIME-README.txt', project / 'NATIVEPC-RUNTIME-README.txt')
    # Never traverse assets, generated code, compiler/work, or the build root.
    # A complete game DLL is deliberately excluded: the user's own XEX
    # is translated by the included compiler on first start.
    hashes = {}
    for name, path in files.items():
        with path.open('rb') as stream:
            hashes[name] = hashlib.file_digest(stream, 'sha256').hexdigest()
    manifest = {'revision': revision, 'status': 'first-launch NativePC runtime candidate; gameplay and render parity not certified', 'sha256': hashes}
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_suffix('.tmp')
    try:
        with zipfile.ZipFile(temp, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=4) as z:
            for name, path in sorted(files.items()):
                z.write(path, name)
            z.writestr('assets/', '')
            z.writestr('NATIVEPC-MANIFEST.json', json.dumps(manifest, indent=2) + '\n')
        with zipfile.ZipFile(temp) as z:
            if z.testzip() or set(z.namelist()) != set(files) | {'assets/', 'NATIVEPC-MANIFEST.json'}:
                raise ValueError('NativePC runtime archive verification failed')
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)
    print(f'NativePC runtime archive: {len(files)} allowlisted files, {output.stat().st_size} bytes')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'crt', 'project', 'output'):
        p.add_argument('--' + name, type=Path, required=True)
    p.add_argument('--revision', required=True)
    a = p.parse_args()
    package(a.build, a.crt, a.project, a.output, a.revision)

if __name__ == '__main__':
    main()
