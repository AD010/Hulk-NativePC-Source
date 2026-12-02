#!/usr/bin/env python3
"""Append only the six verified USA EoR banks to a private Windows ZIP.

The flat executable ZIP is verified separately first. No source bank is
added to a public artifact or accepted from an unverified archive.
"""
import argparse
import base64
import lzma
import hashlib
import json
import re
import os
from pathlib import Path
import shutil
import tempfile
import zipfile

from verify_hulk_release import CORE, OPTIONAL, verify, verify_native_config
from hulk_release_inventory import runtime_files, check_inventory

BANKS = {
    'eor_offline/hulk_shader_bank.bin': (32662388, '994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20'),
    'eor_offline/HEORMAT2.bin': (187000, 'a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d'),
    'eor_offline/HEORREF1.bin': (353208, '1e41834cbf8047fa69cac92a65db5bc1ba157956905d18041f85a473d0a896a1'),
    'eor_offline/HEORSMP1.bin': (598192, '59e304eb096793fc26c2af77a1e8f59ea78b8217405e6f0fb533491690cb72c1'),
    'eor_offline/HEORVRT1.bin': (373984, '82064e54dd6ca98796b08cc92b1f7063321d8e4ca4386bfe861e4569d54f22cd'),
    'eor_offline/HEORCND1.bin': (501060, 'f58d3346f23816d67b40b68e1a770febc96ea85a55be14d35e78e7803bcee123'),
}


PC_UI_PATH = 'eor_offline/HEORPCU1.bin'
PC_UI_SIZE = 143756
PC_UI_SHA = 'f5a12728f15536fd4c91bf0da8af38ef80c78c2c3fdf583ef2deb9cc71c1703e'
PC_UI_XZ_SHA = '3ea81bf2373b489c5a52a47491c263b9bef1c35646c397c7e7977488be4a456f'


def verify_pc_ui_bank(data):
    if len(data) != PC_UI_SIZE or hashlib.sha256(data).hexdigest() != PC_UI_SHA:
        raise ValueError('Private PC UI bank fingerprint mismatch')
    return data


def decode_pc_ui_bank(encoded, output):
    text = Path(encoded).read_bytes()
    if len(text) != 6920:
        raise ValueError('Private PC UI transport size mismatch')
    compressed = base64.b64decode(text, validate=True)
    if hashlib.sha256(compressed).hexdigest() != PC_UI_XZ_SHA:
        raise ValueError('Private PC UI compressed fingerprint mismatch')
    raw = verify_pc_ui_bank(lzma.decompress(compressed))
    Path(output).write_bytes(raw)


def verified_pack(path):
    with zipfile.ZipFile(path) as z:
        entries = z.infolist()
        if len(entries) != len(BANKS) or set(z.namelist()) != set(BANKS):
            raise ValueError('Unexpected private EoR pack entries')
        data = {}
        for info in entries:
            size, sha = BANKS[info.filename]
            if info.is_dir() or info.file_size != size:
                raise ValueError('Private EoR bank size mismatch: ' + info.filename)
            payload = z.read(info)
            if len(payload) != size or hashlib.sha256(payload).hexdigest() != sha:
                raise ValueError('Private EoR bank fingerprint mismatch: ' + info.filename)
            data[info.filename] = payload
        return data


def recover_private_pack(previous_release, output):
    """Recover only pinned bank bytes from a previous private game ZIP."""
    output = Path(output)
    if output.exists():
        raise ValueError('Refusing to overwrite existing private EoR pack')
    with zipfile.ZipFile(previous_release) as z:
        matches = {}
        expected = {name.casefold(): name for name in BANKS}
        for info in z.infolist():
            name = expected.get(info.filename.casefold())
            if name is None:
                continue
            if info.filename != name or name in matches or info.file_size != BANKS[name][0]:
                raise ValueError('Unexpected or duplicate private bank: ' + info.filename)
            matches[name] = info
        if set(matches) != set(BANKS):
            raise ValueError('Previous private release does not contain all six banks')
        fd, temp_name = tempfile.mkstemp(prefix='hulk-recovered-', suffix='.zip', dir=output.parent)
        os.close(fd)
        tmp = Path(temp_name)
        try:
            with zipfile.ZipFile(tmp, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as out:
                for name, info in sorted(matches.items()):
                    payload = z.read(info)
                    if hashlib.sha256(payload).hexdigest() != BANKS[name][1]:
                        raise ValueError('Previous release bank fingerprint mismatch: ' + name)
                    out.writestr(name, payload)
            verified_pack(tmp)
            # Hard link is atomic and does not overwrite an existing pack.
            os.link(tmp, output)
        finally:
            tmp.unlink(missing_ok=True)


def append_private_pack(release, pack, source_sha=None, source_tree=None, pc_ui_bank=None, *, embedded_guest_sync=False):
    if bool(source_sha) != bool(source_tree):
        raise ValueError('Source commit and tree must be recorded together')
    if source_sha and not all(re.fullmatch(r'[0-9a-f]{40}', value) for value in (source_sha, source_tree)):
        raise ValueError('Invalid source commit/tree')
    data = verified_pack(pack)
    if pc_ui_bank is not None:
        data[PC_UI_PATH] = verify_pc_ui_bank(Path(pc_ui_bank).read_bytes())
    release = Path(release)
    verify(release, embedded_guest_sync=embedded_guest_sync)
    with zipfile.ZipFile(release) as z:
        names = z.namelist()
        if len(names) != len({n.casefold() for n in names}) or any('/' in n or '\\' in n for n in names):
            raise ValueError('Expected already-verified flat Windows release ZIP')
        if not {'incredible_hulk.exe', 'incredible_hulk.toml'}.issubset(names):
            raise ValueError('Windows game files absent')
        if 'build_manifest.json' in {n.casefold() for n in names}:
            raise ValueError('Unexpected old build manifest')
        fingerprints = {n: hashlib.sha256(z.read(n)).hexdigest() for n in names}
    fingerprints.update({n: hashlib.sha256(payload).hexdigest() for n, payload in data.items()})
    if source_sha:
        data['build_manifest.json'] = (json.dumps({
            'schema': 1, 'source_commit': source_sha, 'source_tree': source_tree,
            'files_sha256': fingerprints,
            'runtime_status': 'development_build_not_gameplay_certified',
            'embedded_guest_sync': embedded_guest_sync,
        }, indent=2, sort_keys=True) + '\n').encode('utf-8')
    fd, name = tempfile.mkstemp(prefix='hulk-private-', suffix='.zip', dir=release.parent)
    os.close(fd)
    tmp = Path(name)
    try:
        shutil.copyfile(release, tmp)
        with zipfile.ZipFile(tmp, 'a', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for name, payload in sorted(data.items()):
                z.writestr(name, payload)
        with zipfile.ZipFile(tmp) as z:
            if set(z.namelist()) != set(names) | set(data) or z.testzip() is not None:
                raise ValueError('Combined private release ZIP failed verification')
            for name, digest in fingerprints.items():
                if hashlib.sha256(z.read(name)).hexdigest() != digest:
                    raise ValueError('Combined private file changed: ' + name)
            if source_sha and z.read('build_manifest.json') != data['build_manifest.json']:
                raise ValueError('Build manifest changed')
        os.replace(tmp, release)
    finally:
        tmp.unlink(missing_ok=True)


def verify_final_release(path, source_sha, source_tree, *, embedded_guest_sync=False):
    """Verify the actual delivered ZIP, not just the intermediate executable ZIP."""
    if not all(re.fullmatch(r'[0-9a-f]{40}', value)
               for value in (source_sha, source_tree)):
        raise ValueError('Invalid expected source commit/tree')
    required = runtime_files(embedded_guest_sync) | set(BANKS) | {PC_UI_PATH, 'build_manifest.json'}
    with zipfile.ZipFile(path) as z:
        entries = z.infolist()
        names = [entry.filename for entry in entries]
        expected = set(names)
        check_inventory(names, required, OPTIONAL)
        if any(entry.is_dir() or not entry.file_size for entry in entries):
            raise ValueError('Empty or non-file final game entry')
        if z.getinfo('incredible_hulk.toml').file_size > 2 * 1024 * 1024:
            raise ValueError('Release configuration exceeds size bound')
        verify_native_config(z.read('incredible_hulk.toml'))
        for name, (size, _) in BANKS.items():
            if z.getinfo(name).file_size != size:
                raise ValueError('Final bank size mismatch: ' + name)
        if z.getinfo(PC_UI_PATH).file_size != PC_UI_SIZE:
            raise ValueError('Final PC UI bank size mismatch')
        if z.getinfo('build_manifest.json').file_size > 64 * 1024:
            raise ValueError('Final build manifest exceeds size bound')
        manifest = json.loads(z.read('build_manifest.json'))
        if (not isinstance(manifest, dict) or manifest.get('schema') != 1
                or manifest.get('source_commit') != source_sha
                or manifest.get('source_tree') != source_tree
                or manifest.get('runtime_status') != 'development_build_not_gameplay_certified'
                or manifest.get('embedded_guest_sync', False) is not embedded_guest_sync):
            raise ValueError('Final release provenance mismatch')
        fingerprints = manifest.get('files_sha256')
        if not isinstance(fingerprints, dict) or set(fingerprints) != expected - {'build_manifest.json'}:
            raise ValueError('Final manifest file inventory mismatch')
        for name in sorted(fingerprints):
            digest = hashlib.sha256()
            with z.open(name) as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b''):
                    digest.update(block)
            actual = digest.hexdigest()
            if actual != fingerprints[name]:
                raise ValueError('Final manifest fingerprint mismatch: ' + name)
            if name in BANKS and actual != BANKS[name][1]:
                raise ValueError('Final authenticated bank fingerprint mismatch: ' + name)
            if name == PC_UI_PATH and actual != PC_UI_SHA:
                raise ValueError('Final authenticated PC UI fingerprint mismatch')
    return sorted(expected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release', type=Path, nargs='?')
    parser.add_argument('pack', type=Path, nargs='?')
    parser.add_argument('--check-pack', type=Path)
    parser.add_argument('--recover-from-release', type=Path)
    parser.add_argument('--output-pack', type=Path)
    parser.add_argument('--source-sha')
    parser.add_argument('--source-tree')
    parser.add_argument('--decode-pc-ui', type=Path)
    parser.add_argument('--output-pc-ui', type=Path)
    parser.add_argument('--pc-ui-bank', type=Path)
    parser.add_argument('--verify-final', type=Path)
    parser.add_argument('--embedded-guest-sync', action='store_true')
    args = parser.parse_args()
    if args.verify_final:
        if not args.source_sha or not args.source_tree:
            parser.error('--verify-final requires --source-sha and --source-tree')
        verify_final_release(args.verify_final, args.source_sha, args.source_tree,
                             embedded_guest_sync=args.embedded_guest_sync)
        print('[HULK/PRIVATE-PACK] Exact final game inventory and fingerprints verified')
        return
    if args.decode_pc_ui:
        if not args.output_pc_ui:
            parser.error('--decode-pc-ui requires --output-pc-ui')
        decode_pc_ui_bank(args.decode_pc_ui, args.output_pc_ui)
        print('[HULK/PC-UI] 24 original PC textures authenticated')
        return
    if args.output_pc_ui:
        parser.error('--output-pc-ui requires --decode-pc-ui')
    if args.recover_from_release:
        if not args.output_pack:
            parser.error('--recover-from-release requires --output-pack')
        recover_private_pack(args.recover_from_release, args.output_pack)
        print('[HULK/PRIVATE-PACK] Recovered all six authenticated EoR banks')
        return
    if args.output_pack:
        parser.error('--output-pack requires --recover-from-release')
    if args.check_pack:
        verified_pack(args.check_pack)
        print('[HULK/PRIVATE-PACK] All six required banks authenticated before compilation')
        return
    if not args.release or not args.pack:
        parser.error('release and pack are required')
    append_private_pack(args.release, args.pack, args.source_sha, args.source_tree, args.pc_ui_bank,
                        embedded_guest_sync=args.embedded_guest_sync)
    print('[HULK/PRIVATE-PACK] All six authenticated EoR banks included in private release')


if __name__ == '__main__':
    main()
