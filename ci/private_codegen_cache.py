#!/usr/bin/env python3
"""Private cache for already authenticated USA PPC codegen, never public Actions cache."""
import argparse
import hashlib
import json
import os
import re
import shutil
import stat
import tempfile
import zipfile
from pathlib import Path

MAX = 512 << 20
MAX_FILES = 20000
SUFFIXES = {'.cpp', '.c', '.cc', '.h', '.hpp', '.inc', '.cmake', '.json',
            '.d', '.stamp', '.txt', '.map', '.toml', '.hxx'}
REQUIRED = {'default/codegen.partition.json', 'default/incredible_hulk_init.cpp',
            'default/incredible_hulk_register.cpp', 'default/sources.cmake',
            'default/codegen.build.stamp', 'default/codegen.d', 'rexglue.cmake'}


def digest(path):
    with path.open('rb') as f:
        h = hashlib.sha256()
        for data in iter(lambda: f.read(1 << 20), b''):
            h.update(data)
    return h.hexdigest()


def key(root, exe):
    inputs = {name: digest(root / name) for name in (
        'game/default.xex', 'incredible_hulk_manifest.toml',
        'missing_funcs.toml', 'indirect_funcs.toml')}
    # Include the executable and all adjacent dynamic libraries actually
    # available to it; binary identity is deliberately stricter than a
    # Git commit or timestamp.
    inputs['codegen-exe'] = digest(exe)
    for dll in sorted(exe.parent.glob('*.dll')):
        inputs['dll/' + dll.name.lower()] = digest(dll)
    inputs['working-root'] = str(root.resolve())
    inputs['format'] = 'private-codegen-v1'
    return hashlib.sha256(json.dumps(inputs, sort_keys=True).encode()).hexdigest()


def valid(name):
    return (name == 'rexglue.cmake' or
            bool(re.fullmatch(r'default/(?:[A-Za-z0-9_.-]+/)*[A-Za-z0-9_.-]+', name))
            and all(p not in ('.', '..') and not p.endswith(('.', ' '))
                    for p in name.split('/'))
            and Path(name).suffix in SUFFIXES)


def pack(root, exe, archive):
    base = root / 'generated'
    files = {}
    total = 0
    for path in [base / 'rexglue.cmake', *(base / 'default').rglob('*')]:
        if path.is_symlink():
            raise ValueError('unexpected generated symlink')
        if path.is_dir():
            continue
        name = path.relative_to(base).as_posix()
        if not valid(name) or not path.is_file():
            raise ValueError('unexpected generated file type')
        total += path.stat().st_size
        if total > MAX or len(files) >= MAX_FILES:
            raise ValueError('generated source cache exceeds budget')
        files[name] = digest(path)
    if not REQUIRED <= files.keys():
        raise ValueError('required generated files absent')
    with zipfile.ZipFile(archive, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=3) as z:
        z.writestr('manifest.json', json.dumps({'key': key(root, exe), 'files': files}, sort_keys=True))
        for name in sorted(files):
            z.write(base / name, name)
    print('[HULK/CODEGEN-CACHE] Packed verified source inventory:', len(files))


def restore(root, exe, archive):
    base = root / 'generated'
    if (base / 'default').exists() or base.is_symlink():
        raise ValueError('restore only into fresh generated tree')
    if archive.stat().st_size > MAX + (16 << 20):
        raise ValueError('generated archive too large')
    with zipfile.ZipFile(archive) as z:
        infos = z.infolist()
        if len(infos) > MAX_FILES + 1 or len(infos) != len({i.filename.lower() for i in infos}):
            raise ValueError('duplicate or oversized generated inventory')
        if sum(i.file_size for i in infos) > MAX + (16 << 20):
            raise ValueError('generated payload exceeds budget')
        manifest = z.getinfo('manifest.json')
        if manifest.file_size > 8 << 20:
            raise ValueError('oversized manifest')
        m = json.loads(z.read(manifest))
        if m['key'] != key(root, exe):
            raise ValueError('Codegen input identity changed')
        files = m['files']
        if not isinstance(files, dict) or not REQUIRED <= files.keys() or set(files) != set(z.namelist()) - {'manifest.json'}:
            raise ValueError('generated inventory mismatch')
        for i in infos:
            if i.filename == 'manifest.json':
                continue
            if (not valid(i.filename) or stat.S_IFMT(i.external_attr >> 16) not in (0, stat.S_IFREG)
                    or not re.fullmatch(r'[0-9a-f]{64}', files[i.filename])):
                raise ValueError('unsafe generated cache entry')
        base.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=base) as tmp:
            stage = Path(tmp)
            for name, expected in files.items():
                path = stage / name
                path.parent.mkdir(parents=True, exist_ok=True)
                with z.open(name) as src, path.open('xb') as dst:
                    shutil.copyfileobj(src, dst)
                if digest(path) != expected:
                    raise ValueError('generated source digest mismatch')
            # The checked-in glue is the only existing file replaced.
            # No archive content can reach the game, SDK or repository root.
            (stage / 'default').rename(base / 'default')
            os.replace(stage / 'rexglue.cmake', base / 'rexglue.cmake')
    print('[HULK/CODEGEN-CACHE] Exact generated source restored:', len(files))


def guard(root):
    path = root / 'generated/rexglue.cmake'
    text = path.read_text(encoding='utf-8-sig')
    start = 'add_custom_command(\n    OUTPUT "\${CMAKE_CURRENT_SOURCE_DIR}/generated/default/codegen.build.stamp"'.replace('\\$', '$')
    end = 'add_custom_target(incredible_hulk_codegen\n    DEPENDS "\${CMAKE_CURRENT_SOURCE_DIR}/generated/default/codegen.build.stamp")'.replace('\\$', '$')
    if text.count(start) != 1 or text.count(end) != 1:
        raise ValueError('unexpected verified Codegen rule')
    a, b = text.index(start), text.index(end) + len(end)
    if b <= a:
        raise ValueError('invalid Codegen rule order')
    text = (text[:a] + 'if(HULK_PREPARED_CODEGEN)\n'
            '    add_custom_target(incredible_hulk_codegen)\n'
            'else()\n' + text[a:b] + '\nendif()' + text[b:])
    path.write_text(text, encoding='utf-8')


def self_test():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / 'game').mkdir()
        for name in ('game/default.xex', 'incredible_hulk_manifest.toml',
                     'missing_funcs.toml', 'indirect_funcs.toml', 'rexglue.exe'):
            (root / name).write_bytes(name.encode())
        base = root / 'generated'
        for name in REQUIRED:
            p = base / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(name.encode())
        exe, archive = root / 'rexglue.exe', root / 'cache.zip'
        pack(root, exe, archive)
        shutil.rmtree(base / 'default')
        restore(root, exe, archive)
        assert all((base / name).read_bytes() == name.encode() for name in REQUIRED)
        shutil.rmtree(base / 'default')
        (root / 'missing_funcs.toml').write_bytes(b'changed')
        try:
            restore(root, exe, archive)
        except ValueError:
            assert not (base / 'default').exists()
        else:
            raise AssertionError('stale Codegen accepted')
        assert not valid('default/../../escape.cpp')
        assert not valid('default/game.xex')
        assert not valid('default/foo.exe')
        assert not valid('default/../foo.cpp')
    print('[HULK/CODEGEN-CACHE] transport regression passed')


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('mode', choices=('pack', 'restore', 'guard', 'self-test'))
    p.add_argument('root', type=Path, nargs='?')
    p.add_argument('exe', type=Path, nargs='?')
    p.add_argument('archive', type=Path, nargs='?')
    a = p.parse_args()
    try:
        if a.mode == 'self-test':
            self_test()
        elif a.mode == 'guard':
            guard(a.root)
        elif a.mode == 'pack':
            pack(a.root, a.exe, a.archive)
        else:
            restore(a.root, a.exe, a.archive)
    except (ValueError, OSError, KeyError, TypeError, zipfile.BadZipFile) as exc:
        # Do not disclose original guest code or private paths to public logs.
        print('[HULK/CODEGEN-CACHE] rejected:', type(exc).__name__)
        raise SystemExit(1)
