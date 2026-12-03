"""Bind converted PC resources to the exact original index/ARC bytes."""
import hashlib
import re
import stat
from pathlib import Path

BASE_NAMES = frozenset(('index.ind', 'TEXTURES.ARC'))
ARC_NAMES = frozenset(('MODELS.ARC', 'SHADEREF.ARC', 'TEXTURES.ARC'))


def _plain(path, directory=False):
    info = path.lstat()
    if (stat.S_ISLNK(info.st_mode) or getattr(info, 'st_file_attributes', 0) & 0x400 or
            not (stat.S_ISDIR(info.st_mode) if directory else stat.S_ISREG(info.st_mode))):
        raise ValueError('unexpected original PC source type: ' + str(path))
    return info


def _digest(path):
    before = _plain(path)
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    after = _plain(path)
    if (before.st_size, before.st_mtime_ns, before.st_ino) != (after.st_size, after.st_mtime_ns, after.st_ino):
        raise ValueError('original PC source changed while hashing: ' + str(path))
    return h.hexdigest()


def required_sources(preview_files):
    names = set(BASE_NAMES)
    for row in preview_files:
        path = row['path']
        if path.startswith('HulkBridge/Data/') and path.rsplit('/', 1)[-1] in ARC_NAMES:
            names.add(path.rsplit('/', 1)[-1])
        if path.startswith('HulkBridge/shaders/'):
            names.add('SHADEREF.ARC')
    return names


def snapshot(pc_index, pc_data, names):
    names = set(names)
    if not BASE_NAMES <= names <= BASE_NAMES | ARC_NAMES:
        raise ValueError('invalid original PC source inventory')
    pc_index, pc_data = Path(pc_index), Path(pc_data)
    _plain(pc_data, True)
    return [{'path': name, 'sha256': _digest(pc_index if name == 'index.ind' else pc_data / name)}
            for name in sorted(names)]


def verify(pc_index, pc_data, required, expected):
    # Do not allow a manifest to select arbitrary paths or omit a consumed ARC.
    if (not isinstance(expected, list) or any(not isinstance(r, dict) or
            set(r) != {'path', 'sha256'} or not isinstance(r['path'], str) or
            not isinstance(r['sha256'], str) or not re.fullmatch(r'[0-9a-f]{64}', r['sha256'])
            for r in expected) or sorted(r['path'] for r in expected) != sorted(required)):
        raise ValueError('missing or invalid original PC source fingerprints; regenerate the private preview')
    if snapshot(pc_index, pc_data, required) != sorted(expected, key=lambda r: r['path']):
        raise ValueError('original PC index/ARC differs from the conversion source; regenerate the private preview')
