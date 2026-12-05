"""Restore only missing, SHA-authenticated PC2008 research/geometry files."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import tarfile
import tempfile

KINDS = {'research', 'geometry_bank', 'original_or_prior_arc', 'local_test_binary'}


def need(ok, message):
    if not ok:
        raise ValueError(message)


def relative(name):
    need(isinstance(name, str) and name and '\\' not in name and ':' not in name and '\0' not in name, 'invalid path')
    p = PurePosixPath(name)
    need(not p.is_absolute() and p.as_posix() == name and all(x not in ('', '.', '..') for x in p.parts), 'unsafe path: ' + name)
    return p


def load_inventory(path):
    manifest = json.loads(path.read_text(encoding='utf-8'))
    need(manifest.get('format') == 'HulkPC-private-resume-v1', 'inventory format')
    rows = {}
    for row in manifest['files']:
        name = relative(row['path']).as_posix(); sha = row['sha256']; size = row['size']
        need(name not in rows and type(size) is int and size >= 0 and isinstance(sha, str) and len(sha) == 64
             and all(c in '0123456789abcdef' for c in sha) and row['kind'] in KINDS, 'invalid inventory row: ' + name)
        rows[name] = row
    return rows


def plain(path, directory=False):
    s = path.lstat()
    need(not getattr(s, 'st_file_attributes', 0) & 0x400 and (stat.S_ISDIR(s.st_mode) if directory else stat.S_ISREG(s.st_mode)), 'not a plain file/directory: ' + str(path))


def check(path, row):
    plain(path)
    if path.stat().st_size != row['size']:
        return False
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest() == row['sha256']


def safe_target(root, name, mkdir=False):
    p = root
    for part in relative(name).parts[:-1]:
        p = p / part
        if not p.exists() and not p.is_symlink():
            if not mkdir:
                continue
            p.mkdir()
        plain(p, True)
    return root / name


def publish(src, target, row):
    # A temporary sibling is never published until the exact hash matches.
    # Hard-link publication fails if another process created the target;
    # unlike replace(), it never overwrites a newer file.
    with tempfile.NamedTemporaryFile(dir=target.parent, prefix='.resume-', delete=False) as f:
        tmp = Path(f.name)
        try:
            shutil.copyfileobj(src, f, 1 << 20); f.close()
            need(check(tmp, row), 'checkpoint bytes differ: ' + row['path'])
            os.link(tmp, target)
        finally:
            tmp.unlink(missing_ok=True)


def resume(inventory, root, research=None, geometry=None, restore=False):
    rows = load_inventory(inventory)
    if not root.exists():
        need(restore, 'workspace missing; use --restore to create it')
        root.mkdir(parents=True)
    plain(root, True)
    result = {'verified': [], 'restored': [], 'missing': [], 'mismatch': []}
    # Inventory itself must come from the authenticated private checkpoint.
    with tarfile.open(research, 'r:gz') if research else _Null() as archive:
        members = {}
        if archive is not None:
            for member in archive:
                name = relative(member.name).as_posix()
                need(member.isfile() and name not in members, 'unsafe checkpoint member: ' + name)
                if name == 'regression.log':
                    continue
                need(name in rows and rows[name]['kind'] == 'research' and member.size == rows[name]['size'], 'unexpected checkpoint member: ' + name)
                members[name] = member
        for name, row in rows.items():
            target = safe_target(root, name)
            if target.exists() or target.is_symlink():
                if check(target, row): result['verified'].append(name)
                else: result['mismatch'].append(name)
                continue
            if restore and name in members:
                target = safe_target(root, name, True)
                with archive.extractfile(members[name]) as f: publish(f, target, row)
                result['restored'].append(name)
            elif restore and geometry and row['kind'] == 'geometry_bank':
                source = geometry / relative(name).name
                if not source.exists(): result['missing'].append(name); continue
                plain(source)
                target = safe_target(root, name, True)
                with source.open('rb') as f: publish(f, target, row)
                result['restored'].append(name)
            else: result['missing'].append(name)
    return result


class _Null:
    def __enter__(self): return None
    def __exit__(self, *args): return False


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('inventory', 'root'): p.add_argument('--' + name, type=Path, required=True)
    p.add_argument('--research', type=Path); p.add_argument('--geometry', type=Path)
    p.add_argument('--restore', action='store_true')
    args = p.parse_args(); result = resume(**vars(args)); print(json.dumps(result, indent=2))
    raise SystemExit(1 if result['mismatch'] else 0)
