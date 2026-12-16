#!/usr/bin/env python3
"""Track the exact address-set input of pinned XEXRecomp FindOverrides.
Source body changes do not invalidate generated guest code unless they change
PPC_FUNC(sub_XXXXXXXX) membership. The optional saved list is tracked bytewise.
No guest code or original binary is copied or published.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import tempfile

PATTERN = re.compile(rb'PPC_FUNC\(sub_([0-9a-fA-F]{8})')

def inventory(source, saved):
    addresses = set()
    if source.is_dir():
        for base, dirs, files in os.walk(source, followlinks=False):
            # Match C++ recursive_directory_iterator's default: do not
            # descend directory symlinks, but regular-file symlinks count.
            for name in files:
                path = Path(base) / name
                if path.is_file():
                    addresses.update(int(m, 16) for m in PATTERN.findall(path.read_bytes()))
    # FindOverrides also reads the optional adjacent .overrides file.
    # Hash its exact bytes rather than approximating C++ stream parsing.
    saved_digest = hashlib.sha256(saved.read_bytes()).hexdigest() if saved.is_file() else None
    return (json.dumps({'schema': 1, 'addresses': sorted(addresses), 'saved': saved_digest},
                       sort_keys=True, separators=(',', ':')) + '\n').encode()

def write_if_changed(path, data):
    if path.is_file() and path.read_bytes() == data:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        temp = Path(f.name)
        f.write(data)
    try:
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)
    return True

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path)
    p.add_argument('saved', type=Path)
    p.add_argument('output', type=Path)
    a = p.parse_args()
    write_if_changed(a.output, inventory(a.source, a.saved))
