"""Restore exact private bank parts without overwriting an existing result."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import tempfile


def need(ok, message):
    if not ok:
        raise ValueError(message)


def plain(path):
    s = path.lstat()
    need(stat.S_ISREG(s.st_mode) and not getattr(s, 'st_file_attributes', 0) & 0x400,
         'not a plain file: ' + str(path))


def valid_sha(value):
    return isinstance(value, str) and len(value) == 64 and all(c in '0123456789abcdef' for c in value)


def join_parts(manifest, directory, output, expected_sha, expected_bytes):
    """Manifest is descriptive; caller must supply the independently pinned whole SHA."""
    name = manifest['name']
    need(isinstance(name, str) and name == output.name and name not in ('', '.', '..')
         and '/' not in name and '\\' not in name and ':' not in name, 'invalid bank name')
    need(valid_sha(expected_sha) and manifest['sha256'] == expected_sha
         and type(expected_bytes) is int and expected_bytes > 0
         and manifest['bytes'] == expected_bytes, 'whole bank identity')
    parts = manifest['parts']
    need(isinstance(parts, list) and 0 < len(parts) <= 128, 'part count')
    total = 0
    for i, row in enumerate(parts, 1):
        need(row['name'] == f'{name}.{i:03}' and valid_sha(row['sha256'])
             and type(row['bytes']) is int and 0 < row['bytes'] <= 512 << 20,
             'invalid part identity')
        total += row['bytes']
    need(total == expected_bytes, 'part total')
    if output.exists() or output.is_symlink():
        plain(output)
        with output.open('rb') as f:
            need(output.stat().st_size == expected_bytes and
                 hashlib.file_digest(f, 'sha256').hexdigest() == expected_sha,
                 'existing output differs; preserve it')
        return 'already_verified'
    output.parent.mkdir(parents=True, exist_ok=True)
    whole = hashlib.sha256()
    with tempfile.NamedTemporaryFile(dir=output.parent, prefix='.bank-', delete=False) as dst:
        tmp = Path(dst.name)
        try:
            for row in parts:
                p = directory / row['name']
                plain(p)
                need(p.stat().st_size == row['bytes'], 'part size: ' + p.name)
                digest = hashlib.sha256()
                count = 0
                with p.open('rb') as src:
                    while data := src.read(8 << 20):
                        count += len(data)
                        need(count <= row['bytes'], 'part grew during read')
                        digest.update(data)
                        whole.update(data)
                        dst.write(data)
                need(count == row['bytes'] and digest.hexdigest() == row['sha256'],
                     'part SHA mismatch: ' + p.name)
            dst.close()
            need(tmp.stat().st_size == expected_bytes and whole.hexdigest() == expected_sha,
                 'reconstructed bank identity')
            os.link(tmp, output)  # atomic no-overwrite publication
        finally:
            tmp.unlink(missing_ok=True)
    return 'restored'


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--manifest', type=Path, required=True)
    p.add_argument('--directory', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--sha256', required=True)
    p.add_argument('--bytes', type=int, required=True)
    a = p.parse_args()
    manifest = json.loads(a.manifest.read_text(encoding='utf-8'))
    if manifest.get('format') == 'HulkPC-private-category10-recovery-v1':
        rows = [r for r in manifest['files'] if r['name'] == a.output.name]
        need(len(rows) == 1, 'missing or ambiguous bank')
        manifest = rows[0]
    print(join_parts(manifest, a.directory, a.output, a.sha256, a.bytes))
