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


def identity(root, exe):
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
    return inputs


def identity_key(inputs):
    return hashlib.sha256(json.dumps(inputs, sort_keys=True).encode()).hexdigest()


def key(root, exe):
    return identity_key(identity(root, exe))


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
    inputs = identity(root, exe)
    archive.parent.mkdir(parents=True, exist_ok=True)
    # A failed pack must not replace the last valid cache or leave a partial
    # ZIP at the path the private release upload checks for.
    with tempfile.TemporaryDirectory(dir=archive.parent) as tmp:
        candidate = Path(tmp) / 'codegen.zip'
        with zipfile.ZipFile(candidate, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=3) as z:
            z.writestr('manifest.json', json.dumps({'key': identity_key(inputs),
                       'inputs': inputs, 'files': files}, sort_keys=True))
            for name in sorted(files):
                z.write(base / name, name)
        os.replace(candidate, archive)
    print('[HULK/CODEGEN-CACHE] Packed verified source inventory:', len(files))



def equivalent_manifest_transport(root, previous, current, stored_key):
    # Only permit LF/CRLF variants of the exact reviewed entrypoint manifest.
    # All other identity fields, including discovered functions, XEX,
    # codegen executable, DLLs and working root, remain byte-exact.
    if not isinstance(previous, dict) or identity_key(previous) != stored_key:
        return False
    name = 'incredible_hulk_manifest.toml'
    if previous.keys() != current.keys():
        return False
    if any(previous[k] != current[k] for k in current if k != name):
        return False
    raw = (root / name).read_bytes()
    lf = raw.replace(b'\r\n', b'\n')
    crlf = lf.replace(b'\n', b'\r\n')
    # An arbitrary changed manifest is not eligible for the exception.
    pin = hashlib.sha1(b'blob ' + str(len(lf)).encode() + b'\0' + lf).hexdigest()
    if pin != '6068a38717b1cddc3614adff0890f40835a877af':
        return False
    if raw not in (lf, crlf) or hashlib.sha256(raw).hexdigest() != current[name]:
        return False
    return previous[name] in (hashlib.sha256(lf).hexdigest(),
                              hashlib.sha256(crlf).hexdigest())


def read_manifest(z, root, exe):
    infos = z.infolist()
    if len(infos) > MAX_FILES + 1 or len(infos) != len({i.filename.lower() for i in infos}):
        raise ValueError('duplicate or oversized generated inventory')
    if sum(i.file_size for i in infos) > MAX + (16 << 20):
        raise ValueError('generated payload exceeds budget')
    manifest = z.getinfo('manifest.json')
    if manifest.file_size > 8 << 20:
        raise ValueError('oversized manifest')
    m = json.loads(z.read(manifest))
    current = identity(root, exe)
    if m['key'] != identity_key(current) and equivalent_manifest_transport(
            root, m.get('inputs'), current, m['key']):
        print('[HULK/CODEGEN-CACHE] Reusing reviewed LF/CRLF manifest variant')
    elif m['key'] != identity_key(current):
        previous = m.get('inputs')
        if isinstance(previous, dict) and identity_key(previous) == m['key']:
            changed = []
            for name in ('game/default.xex', 'incredible_hulk_manifest.toml',
                         'missing_funcs.toml', 'indirect_funcs.toml', 'codegen-exe',
                         'working-root', 'format'):
                if previous.get(name) != current[name]:
                    changed.append(name)
            if ({k: v for k, v in previous.items() if k.startswith('dll/')} !=
                    {k: v for k, v in current.items() if k.startswith('dll/')}):
                changed.append('adjacent-dlls')
            print('[HULK/CODEGEN-CACHE] Changed inputs:', ', '.join(changed) or 'other')
        else:
            print('[HULK/CODEGEN-CACHE] Changed inputs: legacy-key-only')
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
    return files


def restore(root, exe, archive):
    base = root / 'generated'
    if (base / 'default').exists() or base.is_symlink():
        raise ValueError('restore only into fresh generated tree')
    if archive.stat().st_size > MAX + (16 << 20):
        raise ValueError('generated archive too large')
    with zipfile.ZipFile(archive) as z:
        files = read_manifest(z, root, exe)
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
            try:
                os.replace(stage / 'rexglue.cmake', base / 'rexglue.cmake')
            except OSError:
                (base / 'default').rename(stage / 'default')
                raise
    print('[HULK/CODEGEN-CACHE] Exact generated source restored:', len(files))


def guarded_text(text):
    start = 'add_custom_command(\n    OUTPUT "\${CMAKE_CURRENT_SOURCE_DIR}/generated/default/codegen.build.stamp"'.replace('\\$', '$')
    end = 'add_custom_target(incredible_hulk_codegen\n    DEPENDS "\${CMAKE_CURRENT_SOURCE_DIR}/generated/default/codegen.build.stamp")'.replace('\\$', '$')
    if text.count(start) != 1 or text.count(end) != 1:
        raise ValueError('unexpected verified Codegen rule')
    a, b = text.index(start), text.index(end) + len(end)
    if b <= a:
        raise ValueError('invalid Codegen rule order')
    prefix = ('if(HULK_PREPARED_CODEGEN)\n'
              '    add_custom_target(incredible_hulk_codegen)\nelse()\n')
    if prefix in text:
        if text.count(prefix) != 1 or not text[:a].endswith(prefix) or not text[b:].startswith('\nendif()'):
            raise ValueError('invalid existing Codegen guard')
        return text
    return text[:a] + prefix + text[a:b] + '\nendif()' + text[b:]


def guard(root):
    path = root / 'generated/rexglue.cmake'
    text = path.read_text(encoding='utf-8-sig')
    updated = guarded_text(text)
    if updated != text:
        path.write_text(updated, encoding='utf-8')


def reuse_local(root, exe, archive):
    base = root / 'generated'
    if not (base / 'default').exists():
        restore(root, exe, archive)
        return
    if base.is_symlink() or (base / 'default').is_symlink():
        raise ValueError('unexpected generated symlink')
    if archive.stat().st_size > MAX + (16 << 20):
        raise ValueError('generated archive too large')
    with zipfile.ZipFile(archive) as z:
        files = read_manifest(z, root, exe)
        actual = set()
        for path in [base / 'rexglue.cmake', *(base / 'default').rglob('*')]:
            if path.is_symlink():
                raise ValueError('unexpected generated symlink')
            if path.is_dir():
                continue
            name = path.relative_to(base).as_posix()
            if name not in files or not path.is_file():
                raise ValueError('local generated inventory changed')
            actual.add(name)
            if digest(path) == files[name]:
                continue
            # The prepared CMake guard is the only permitted transformation.
            # Compare its exact text after platform newline normalization.
            if name == 'rexglue.cmake':
                raw = z.read(name)
                if hashlib.sha256(raw).hexdigest() == files[name]:
                    source = raw.decode('utf-8-sig').replace('\r\n', '\n').replace('\r', '\n')
                    if path.read_text(encoding='utf-8-sig') == guarded_text(source):
                        continue
            raise ValueError('local generated source digest mismatch')
        if actual != set(files):
            raise ValueError('local generated inventory changed')
    print('[HULK/CODEGEN-CACHE] Exact local generated source reused:', len(files))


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
        # Repeat the build with an exact input, then with a guarded glue.
        (root / 'missing_funcs.toml').write_bytes(b'missing_funcs.toml')
        restore(root, exe, archive)
        glue = base / 'rexglue.cmake'
        glue.write_text('add_custom_command(\n    OUTPUT "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/codegen.build.stamp"\n)\n'
                        'add_custom_target(incredible_hulk_codegen\n    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/codegen.build.stamp")\n', encoding='utf-8')
        pack(root, exe, archive)
        reuse_local(root, exe, archive)
        guard(root)
        prepared = glue.read_bytes()
        before = glue.stat().st_mtime_ns
        guard(root)
        assert glue.read_bytes() == prepared and glue.stat().st_mtime_ns == before
        reuse_local(root, exe, archive)
        item = base / 'default/incredible_hulk_init.cpp'
        original = item.read_bytes()
        for change in ('edited', 'extra', 'missing', 'tool', 'manifest', 'glue'):
            extra = base / 'default/unexpected.cpp'
            if change == 'edited': item.write_bytes(b'wrong')
            if change == 'extra': extra.write_bytes(b'extra')
            if change == 'missing': item.unlink()
            if change == 'tool': exe.write_bytes(b'other exe')
            if change == 'manifest': (root / 'incredible_hulk_manifest.toml').write_bytes(b'other manifest')
            if change == 'glue': glue.write_bytes(prepared + b'changed')
            try:
                reuse_local(root, exe, archive)
            except ValueError:
                pass
            else:
                raise AssertionError('changed local input accepted: ' + change)
            item.write_bytes(original)
            extra.unlink(missing_ok=True)
            exe.write_bytes(b'rexglue.exe')
            (root / 'incredible_hulk_manifest.toml').write_bytes(b'incredible_hulk_manifest.toml')
            glue.write_bytes(prepared)
        reuse_local(root, exe, archive)
        # A failed replacement must keep the previous valid archive.
        prior = archive.read_bytes()
        item.unlink()
        try:
            pack(root, exe, archive)
        except ValueError:
            assert archive.read_bytes() == prior
        else:
            raise AssertionError('incomplete generated tree packed')
        shutil.rmtree(base / 'default')
        reuse_local(root, exe, archive)
        assert item.read_bytes() == original
        guard(root)
        reuse_local(root, exe, archive)

        # Exercise the real cache archive restore, not a mocked cache hit.
        manifest = root / 'incredible_hulk_manifest.toml'
        lf = (b'# Generated by ReXGlue v0.10.0 on 2026-11-02 13:31:45 UTC.\n'
              b'# BUILD_WINDOWS.ps1 stages the verified USA default.xex in game/.\n'
              b'# Original game resources stay outside the source repository.\n\n'
              b'[project]\nname = "incredible_hulk"\nsdk_version = "0.10.0"\n'
              b'game_root = "game"\n\n[entrypoint]\nfile_path = "game/default.xex"\n'
              b'out_directory_path = "generated/default"\n'
              b'includes = ["missing_funcs.toml", "indirect_funcs.toml"]\n')
        crlf = lf.replace(b'\n', b'\r\n')
        for old, new in ((lf, crlf), (crlf, lf)):
            manifest.write_bytes(old)
            pack(root, exe, archive)
            manifest.write_bytes(new)
            reuse_local(root, exe, archive)
            shutil.rmtree(base / 'default')
            restore(root, exe, archive)
            assert item.read_bytes() == original
            for bad in (new + b'# unreviewed\n', new.replace(b'0.10.0', b'0.10.1'),
                        b'\xef\xbb\xbf' + new, lf.replace(b'\n', b'\r\n', 1)):
                manifest.write_bytes(bad)
                try:
                    reuse_local(root, exe, archive)
                except ValueError:
                    pass
                else:
                    raise AssertionError('unreviewed manifest accepted')
            manifest.write_bytes(new)
            for name in ('missing_funcs.toml', 'indirect_funcs.toml', 'game/default.xex', 'rexglue.exe'):
                path = root / name
                saved = path.read_bytes()
                path.write_bytes(saved + b'changed')
                try:
                    reuse_local(root, exe, archive)
                except ValueError:
                    pass
                else:
                    raise AssertionError('stale dependency accepted: ' + name)
                path.write_bytes(saved)
            reuse_local(root, exe, archive)
    print('[HULK/CODEGEN-CACHE] transport regression passed')


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('mode', choices=('pack', 'restore', 'reuse-local', 'guard', 'self-test'))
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
        elif a.mode == 'reuse-local':
            reuse_local(a.root, a.exe, a.archive)
        else:
            restore(a.root, a.exe, a.archive)
    except (ValueError, OSError, KeyError, TypeError, zipfile.BadZipFile) as exc:
        # Do not disclose original guest code or private paths to public logs.
        print('[HULK/CODEGEN-CACHE] rejected:', type(exc).__name__)
        raise SystemExit(1)
