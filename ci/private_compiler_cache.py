#!/usr/bin/env python3
"""Bounded private transport for sccache v0.10.0 disk entries only."""
import argparse
import hashlib
import re
import shutil
import stat
import tempfile
import zipfile
from pathlib import Path

MAX_BYTES = 1600 * 1024 * 1024  # 1536 MiB sccache plus bounded transport headroom
MAX_ENTRIES = 100000
KEY = re.compile(r'([0-9a-f])/([0-9a-f])/([0-9a-f]{64})\Z')


def valid_key(name):
    m = KEY.fullmatch(name)
    return bool(m and m[1] == m[3][0] and m[2] == m[3][1])


def pack(root, archive):
    entries = []
    total = 0
    for path in root.glob('*/*/*'):
        name = path.relative_to(root).as_posix()
        if not valid_key(name):
            continue
        if any(p.is_symlink() for p in (path, path.parent, path.parent.parent)) or not path.is_file():
            raise ValueError('invalid cache entry type')
        total += path.stat().st_size
        entries.append((path, name))
        if total > MAX_BYTES or len(entries) > MAX_ENTRIES:
            raise ValueError('cache exceeds transport budget')
    if not entries:
        raise ValueError('no reusable compiler cache entries')
    with zipfile.ZipFile(archive, 'x', compression=zipfile.ZIP_STORED) as z:
        for path, name in sorted(entries):
            z.write(path, name)
    print(f'[HULK/CACHE] packed {len(entries)} entries, {total} bytes')


def restore(archive, root):
    if root.exists():
        raise ValueError('restore requires a new directory')
    if archive.stat().st_size > MAX_BYTES + 32 * 1024 * 1024:
        raise ValueError('cache archive too large')
    with zipfile.ZipFile(archive) as z:
        items = z.infolist()
        names = set()
        total = 0
        if not items or len(items) > MAX_ENTRIES:
            raise ValueError('invalid cache entry count')
        for item in items:
            name = item.filename
            mode = stat.S_IFMT(item.external_attr >> 16)
            total += item.file_size
            if (not valid_key(name) or name in names or mode not in (0, stat.S_IFREG)
                    or item.compress_type != zipfile.ZIP_STORED or item.flag_bits & 1
                    or total > MAX_BYTES):
                raise ValueError('invalid cache entry metadata')
            names.add(name)
        root.mkdir(parents=True)
        try:
            for item in items:
                target = root / item.filename
                target.parent.mkdir(parents=True, exist_ok=True)
                with z.open(item) as src, target.open('xb') as dst:
                    shutil.copyfileobj(src, dst)
        except BaseException:
            shutil.rmtree(root)
            raise
    print(f'[HULK/CACHE] restored {len(items)} entries, {total} bytes')


def fingerprint(root):
    """Return a deterministic inventory fingerprint for immutable sccache entries."""
    if not root.is_dir():
        raise ValueError('compiler cache root is missing')
    entries = []
    total = 0
    for path in root.glob('*/*/*'):
        name = path.relative_to(root).as_posix()
        if not valid_key(name):
            continue
        if any(p.is_symlink() for p in (path, path.parent, path.parent.parent)) or not path.is_file():
            raise ValueError('invalid cache entry type')
        size = path.stat().st_size
        total += size
        entries.append((name, size))
    if not entries or total > MAX_BYTES or len(entries) > MAX_ENTRIES:
        raise ValueError('empty or oversized compiler cache inventory')
    h = hashlib.sha256()
    for name, size in sorted(entries):
        h.update(name.encode('ascii'))
        h.update(b'\0')
        h.update(str(size).encode('ascii'))
        h.update(b'\n')
    return f'{len(entries)}\t{total}\t{h.hexdigest()}'


def self_test():
    key = 'ab' + '0' * 62
    name = 'a/b/' + key
    with tempfile.TemporaryDirectory() as d:
        p = Path(d)
        src = p / 'src'
        (src / 'a/b').mkdir(parents=True)
        (src / name).write_bytes(b'object')
        (src / 'preprocessor').mkdir()
        (src / 'preprocessor/ignored').write_bytes(b'not transported')
        pack(src, p / 'good.zip')
        restore(p / 'good.zip', p / 'out')
        assert (p / 'out' / name).read_bytes() == b'object'
        assert fingerprint(src) == fingerprint(p / 'out')
        assert not (p / 'out/preprocessor').exists()
        for i, bad in enumerate(('../outside', 'C:/outside', 'b/b/' + key, 'a/b/' + key + '.exe')):
            archive = p / f'bad{i}.zip'
            with zipfile.ZipFile(archive, 'w') as z:
                z.writestr(bad, b'x')
            target = p / f'bad{i}'
            try:
                restore(archive, target)
            except ValueError:
                assert not target.exists()
            else:
                raise AssertionError('unsafe entry accepted')
        with zipfile.ZipFile(p / 'link.zip', 'w') as z:
            info = zipfile.ZipInfo(name)
            info.create_system = 3
            info.external_attr = (stat.S_IFLNK | 0o777) << 16
            z.writestr(info, b'outside')
        try:
            restore(p / 'link.zip', p / 'link')
        except ValueError:
            assert not (p / 'link').exists()
        else:
            raise AssertionError('symlink accepted')
    print('[HULK/CACHE] transport regression passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('mode', choices=('pack', 'restore', 'fingerprint', 'self-test'))
    parser.add_argument('root', type=Path, nargs='?')
    parser.add_argument('archive', type=Path, nargs='?')
    args = parser.parse_args()
    if args.mode == 'self-test':
        self_test()
    elif args.mode == 'fingerprint':
        if args.root is None:
            parser.error('root required')
        print(fingerprint(args.root))
    elif args.root is None or args.archive is None:
        parser.error('root and archive required')
    elif args.mode == 'pack':
        pack(args.root, args.archive)
    else:
        restore(args.archive, args.root)
