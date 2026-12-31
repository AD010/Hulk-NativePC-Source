#!/usr/bin/env python3
"""Build the authenticated private NativePC ZIP from a verified runtime ZIP.

The flat executable ZIP is verified separately first. The final archive adds
six pinned USA EoR banks, the authenticated PC UI bank, the staged game/
directory, and a source/file-hash manifest. It is uploaded only to hulk-cloud.
"""
import argparse
import base64
import lzma
import hashlib
import json
import re
import os
from pathlib import Path, PurePosixPath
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
USA_INDEX_SHA256 = 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
USA_INDEX_ARCHIVE_PATHS = frozenset({
    'game/index.ind', 'game/xenon/index.ind',
    'game/xenon/usenglish/index.ind', 'game/xenon/ukenglish/index.ind',
    # OriginalArchiveLocations also accepts language directories directly
    # below Data/Assets, with archives kept in the parent directory.
    'game/usenglish/index.ind', 'game/ukenglish/index.ind',
    'game/data/index.ind', 'game/assets/index.ind',
    'game/data/xenon/index.ind', 'game/data/xenon/usenglish/index.ind',
    'game/data/xenon/ukenglish/index.ind',
    # Canonical Windows install root used by the NativePC release.
    'data/index.ind', 'data/assets/index.ind',
    'data/xenon/index.ind', 'data/xenon/usenglish/index.ind',
    'data/xenon/ukenglish/index.ind',
    # Earlier private NativePC archives used assets/ before the unified
    # portable game/ layout. These aliases map to the same USA game paths.
    'assets/data/index.ind', 'assets/assets/index.ind',
    'assets/data/xenon/index.ind', 'assets/data/xenon/usenglish/index.ind',
    'assets/data/xenon/ukenglish/index.ind',
    # OriginalArchiveLocations also accepts localized index paths directly
    # below Data/Assets, with the full archive family kept in the parent.
    'data/usenglish/index.ind', 'data/ukenglish/index.ind',
    'assets/usenglish/index.ind', 'assets/ukenglish/index.ind',
})
USA_INDEX_BASENAMES = frozenset({
    'index.ind', 'index(1).ind', 'index(2).ind', 'index(3).ind',
})
USA_INDEX_ARCHIVE_PATHS = USA_INDEX_ARCHIVE_PATHS | frozenset(
    path.rsplit('/', 1)[0] + '/' + basename
    for path in USA_INDEX_ARCHIVE_PATHS
    for basename in USA_INDEX_BASENAMES
)
FORBIDDEN_GAME_SUFFIXES = frozenset({'.xex', '.xbe', '.iso', '.xiso'})

USA_GAME_ARCHIVE_SHA256 = {
    'models.arc': 'dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c',
    'textures.arc': 'fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e',
    'datasets.arc': '4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede',
}
USA_TEXTURE_STREAM_ARCHIVE_NAMES = frozenset({
    'texstreams.arc', 'texstream.arc', 'texstrea.arc',
})
USA_TEXTURE_STREAM_SHA256 = '4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229'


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


def extract_verified_pack(path, output):
    """Extract the exact six authenticated EoR banks into one runtime directory."""
    data = verified_pack(path)
    output = Path(output)
    if output.exists():
        if not output.is_dir() or any(output.iterdir()):
            raise ValueError('Refusing to overwrite a non-empty EoR source directory')
    else:
        output.mkdir(parents=True)
    names = {}
    for archive_name, payload in data.items():
        name = Path(archive_name).name
        if name in names or not re.fullmatch(r'[A-Z0-9_]+\.bin|hulk_shader_bank\.bin', name):
            raise ValueError('Unexpected or duplicate EoR source bank name')
        names[name] = payload
    expected = {'hulk_shader_bank.bin', 'HEORMAT2.bin', 'HEORREF1.bin',
                'HEORSMP1.bin', 'HEORVRT1.bin', 'HEORCND1.bin'}
    if set(names) != expected:
        raise ValueError('Authenticated EoR source bank set is incomplete')
    for name, payload in names.items():
        target = output / name
        temp = output / (name + '.tmp')
        temp.write_bytes(payload)
        os.replace(temp, target)
    return sorted(names)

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


def sha256_file(path):
    digest = hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def valid_game_archive_name(name):
    """Accept only ordinary files strictly below the canonical Windows Data/ root."""
    if not isinstance(name, str) or not name.casefold().startswith('data/'):
        return False
    parts = name.split('/')
    if len(parts) < 2:
        return False
    for part in parts:
        if (not part or part in ('.', '..') or ':' in part or chr(92) in part
                or any(ch in part for ch in '<>\"|?*')
                or part.endswith((' ', '.')) or any(ord(ch) < 32 for ch in part)
                or Path(part).suffix.casefold() in FORBIDDEN_GAME_SUFFIXES):
            return False
        stem = part.split('.', 1)[0].upper()
        if stem in {'CON', 'PRN', 'AUX', 'NUL'} or re.fullmatch(r'COM[1-9]|LPT[1-9]', stem):
            return False
    return True


def valid_portable_game_data_name(name):
    """Validate a game-data member under either historical portable root."""
    if not isinstance(name, str):
        return False
    if name.casefold().startswith('data/'):
        canonical = name
    elif name.startswith('game/'):
        canonical = 'Data/' + name[len('game/'):]
    elif name.startswith('assets/'):
        canonical = 'Data/' + name[len('assets/'):]
    else:
        return False
    return valid_game_archive_name(canonical)



def _portable_data_location(name):
    if not isinstance(name, str) or '/' not in name:
        return None
    root, relative = name.split('/', 1)
    if root.casefold() not in {'data', 'game', 'assets'} or not relative:
        return None
    path = PurePosixPath(relative)
    if not path.parts or path.is_absolute():
        return None
    return root.casefold(), path


def verify_original_archive_family(file_hashes):
    """Require a complete pinned USA archive family in a loader-supported directory."""
    index_matches = []
    for name, digest in file_hashes.items():
        location = _portable_data_location(name)
        if location is None:
            continue
        _, relative = location
        candidate_key = ('game/' + relative.as_posix()).casefold()
        if (candidate_key in USA_INDEX_ARCHIVE_PATHS and
                relative.name.casefold() in USA_INDEX_BASENAMES and
                digest == USA_INDEX_SHA256):
            index_matches.append((name, location[0], relative))

    if not index_matches:
        raise ValueError('Final USA INDEX.IND fingerprint missing or invalid')

    # OriginalArchiveLocations also pairs an index under USENGLISH/UKENGLISH
    # with the parent archive directory, in addition to its own directory.
    archive_directories = set()
    for _index_name, root, relative in index_matches:
        parent = relative.parent
        archive_directories.add((root, parent.as_posix().casefold()))
        if parent.name.casefold() in {'usenglish', 'ukenglish'}:
            archive_directories.add((root, parent.parent.as_posix().casefold()))

    complete_families = []
    first_failure = None
    requirements = [
        (filename.upper(), frozenset({filename}), expected)
        for filename, expected in USA_GAME_ARCHIVE_SHA256.items()
    ]
    requirements.append((
        'TEXSTREAMS.ARC',
        USA_TEXTURE_STREAM_ARCHIVE_NAMES,
        USA_TEXTURE_STREAM_SHA256,
    ))

    for root, parent in sorted(archive_directories):
        family_hashes = {}
        candidate_files = {}
        complete = True
        for label, basenames, expected_sha in requirements:
            matches = []
            for name, digest in file_hashes.items():
                location = _portable_data_location(name)
                if location is None:
                    continue
                candidate_root, relative = location
                if (candidate_root == root and
                        relative.parent.as_posix().casefold() == parent and
                        relative.name.casefold() in basenames):
                    matches.append((name, digest))
            if not matches:
                first_failure = first_failure or (
                    'Original USA archive family is incomplete: missing same-directory ' + label
                )
                complete = False
                break
            if len(matches) != 1:
                first_failure = first_failure or (
                    'Original USA archive family is ambiguous: multiple same-directory ' + label
                )
                complete = False
                break
            name, actual_sha = matches[0]
            if actual_sha != expected_sha:
                first_failure = first_failure or (
                    'Original USA archive fingerprint mismatch: ' + label
                )
                complete = False
                break
            candidate_files[name] = actual_sha
        if complete:
            # Record one pinned full-USA index that authorizes this same
            # archive directory. Duplicate index filenames with identical
            # SHA values in the same directory are harmless and accepted.
            matching_indices = []
            for index_name, index_root, index_relative in index_matches:
                if index_root != root:
                    continue
                index_parent = index_relative.parent
                same_directory = index_parent.as_posix().casefold() == parent
                localized_parent = (
                    index_parent.name.casefold() in {'usenglish', 'ukenglish'} and
                    index_parent.parent.as_posix().casefold() == parent
                )
                if same_directory or localized_parent:
                    matching_indices.append(index_name)
            if not matching_indices:
                continue
            for index_name in matching_indices:
                # Preserve the actual portable root (Data/game/assets), not
                # a hard-coded alias, in the returned manifest cache keys.
                portable_root = index_name.split('/', 1)[0]
                suffix = index_name.split('/', 1)[1]
                portable_name = portable_root + '/' + suffix
                candidate_files[portable_name] = USA_INDEX_SHA256
            complete_families.append(candidate_files)

    if not complete_families:
        raise ValueError(first_failure or 'Original USA archive family is incomplete')
    if len(complete_families) != 1:
        raise ValueError('Original USA archive family is ambiguous across multiple complete directories')
    return complete_families[0]

def collect_game_files(game_root, *, return_family_hashes=False):
    """Return safe archive-name -> file-path entries without loading game data into RAM."""
    root_arg = Path(game_root)
    if root_arg.is_symlink() or not root_arg.is_dir():
        raise ValueError('Portable game root is missing or is a symbolic link')
    root = root_arg.resolve(strict=True)
    result = {}
    seen = set()
    for current, directories, filenames in os.walk(root, topdown=True, followlinks=False):
        base = Path(current)
        directories.sort(key=str.casefold)
        filenames.sort(key=str.casefold)
        for directory in directories:
            candidate = base / directory
            if candidate.is_symlink():
                raise ValueError('Symbolic link in portable game directory: ' + directory)
        for filename in filenames:
            source = base / filename
            if source.is_symlink() or not source.is_file():
                raise ValueError('Non-regular file in portable game directory')
            relative = PurePosixPath(source.relative_to(root).as_posix())
            if relative.parts and relative.parts[0].casefold() in {'data', 'assets'}:
                relative = PurePosixPath(*relative.parts[1:])
            if not relative.parts:
                raise ValueError('Empty relative Windows Data path')
            archive_name = 'Data/' + relative.as_posix()
            if not valid_game_archive_name(archive_name):
                raise ValueError('Unsafe portable game path: ' + archive_name)
            folded = archive_name.casefold()
            if folded in seen:
                raise ValueError('Case-insensitive duplicate portable game path: ' + archive_name)
            seen.add(folded)
            if source.stat().st_size <= 0:
                raise ValueError('Empty portable game file: ' + archive_name)
            result[archive_name] = source
    family_names = set(USA_GAME_ARCHIVE_SHA256) | set(USA_TEXTURE_STREAM_ARCHIVE_NAMES)
    candidate_hashes = {}
    for name, source in result.items():
        relative = name.split('/', 1)[1]
        candidate_key = ('game/' + relative).casefold()
        if (candidate_key in USA_INDEX_ARCHIVE_PATHS or
                PurePosixPath(relative).name.casefold() in family_names):
            candidate_hashes[name] = sha256_file(source)
    family_hashes = verify_original_archive_family(candidate_hashes)
    if return_family_hashes:
        return result, family_hashes
    return result


def append_private_pack(release, pack, source_sha=None, source_tree=None, pc_ui_bank=None, *, game_root, embedded_guest_sync=False):
    if bool(source_sha) != bool(source_tree):
        raise ValueError('Source commit and tree must be recorded together')
    if source_sha and not all(re.fullmatch(r'[0-9a-f]{40}', value) for value in (source_sha, source_tree)):
        raise ValueError('Invalid source commit/tree')
    data = verified_pack(pack)
    if pc_ui_bank is None:
        raise ValueError('Final private game ZIP requires the authenticated PC UI bank')
    data[PC_UI_PATH] = verify_pc_ui_bank(Path(pc_ui_bank).read_bytes())
    game_files, game_family_hashes = collect_game_files(game_root, return_family_hashes=True)
    release = Path(release)
    verify(release, embedded_guest_sync=embedded_guest_sync)
    with zipfile.ZipFile(release) as z:
        names = z.namelist()
        if len(names) != len({n.casefold() for n in names}) or any('/' in n or chr(92) in n for n in names):
            raise ValueError('Expected already-verified flat Windows release ZIP')
        if not {'incredible_hulk.exe', 'incredible_hulk.toml'}.issubset(names):
            raise ValueError('Windows game files absent')
        if 'build_manifest.json' in {n.casefold() for n in names}:
            raise ValueError('Unexpected old build manifest')
        fingerprints = {n: hashlib.sha256(z.read(n)).hexdigest() for n in names}
    if set(game_files) & (set(names) | set(data)):
        raise ValueError('Portable game files collide with runtime or authenticated bank paths')
    fingerprints.update({n: hashlib.sha256(payload).hexdigest() for n, payload in data.items()})
    fingerprints.update({
        n: game_family_hashes.get(n) or sha256_file(path)
        for n, path in game_files.items()
    })
    if source_sha:
        data['build_manifest.json'] = (json.dumps({
            'schema': 1, 'source_commit': source_sha, 'source_tree': source_tree,
            'files_sha256': fingerprints,
            'runtime_status': 'development_build_not_gameplay_certified',
            'embedded_guest_sync': embedded_guest_sync,
        }, indent=2, sort_keys=True) + '\n').encode('utf-8')
    elif not source_sha:
        raise ValueError('Final private game ZIP requires source commit and source tree provenance')
    fd, name = tempfile.mkstemp(prefix='hulk-private-', suffix='.zip', dir=release.parent)
    os.close(fd)
    tmp = Path(name)
    try:
        shutil.copyfile(release, tmp)
        with zipfile.ZipFile(tmp, 'a', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for name, payload in sorted(data.items()):
                z.writestr(name, payload)
            for name, path in sorted(game_files.items()):
                z.write(path, arcname=name)
        expected_names = set(names) | set(data) | set(game_files)
        with zipfile.ZipFile(tmp) as z:
            if set(z.namelist()) != expected_names or z.testzip() is not None:
                raise ValueError('Combined private release ZIP failed verification')
            for name, expected_digest in fingerprints.items():
                digest = hashlib.sha256()
                with z.open(name) as stream:
                    for block in iter(lambda: stream.read(1024 * 1024), b''):
                        digest.update(block)
                if digest.hexdigest() != expected_digest:
                    raise ValueError('Combined private file changed: ' + name)
            if z.read('build_manifest.json') != data['build_manifest.json']:
                raise ValueError('Build manifest changed')
        os.replace(tmp, release)
    finally:
        tmp.unlink(missing_ok=True)


def verify_final_release(path, source_sha, source_tree, *, embedded_guest_sync=False,
                         allow_legacy_runtime=False):
    """Verify the delivered ZIP; legacy ReX is allowed only while recovering source data."""
    if not all(re.fullmatch(r'[0-9a-f]{40}', value)
               for value in (source_sha, source_tree)):
        raise ValueError('Invalid expected source commit/tree')
    required = runtime_files(embedded_guest_sync) | set(BANKS) | {
        PC_UI_PATH, 'build_manifest.json'
    }
    with zipfile.ZipFile(path) as z:
        entries = z.infolist()
        names = [entry.filename for entry in entries]
        if len(names) != len({name.casefold() for name in names}):
            raise ValueError('Duplicate final archive entries (case-insensitive)')
        data_roots = {
            name.split('/', 1)[0].casefold()
            for name in names
            if '/' in name and name.split('/', 1)[0].casefold() in {'data', 'game', 'assets'}
        }
        if not data_roots:
            raise ValueError('Final portable ZIP is missing the USA Data/ directory')
        if len(data_roots) != 1:
            raise ValueError('Final portable ZIP mixes Windows Data/ and legacy data roots')
        data_root = next(iter(data_roots))
        data_names = {
            name for name in names
            if '/' in name and name.split('/', 1)[0].casefold() == data_root
        }
        if any(not valid_portable_game_data_name(name) for name in data_names):
            raise ValueError('Unsafe path or Xbox executable/image in final portable game directory')
        fixed_names = [name for name in names
                       if not ('/' in name and name.split('/', 1)[0].casefold() == data_root)]
        legacy_optional = {'rexruntime.dll', 'rexgpu-xenos.dll'} if allow_legacy_runtime else set()
        check_inventory(fixed_names, required, set(OPTIONAL) | legacy_optional)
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
        expected = set(names)
        if not isinstance(fingerprints, dict) or set(fingerprints) != expected - {'build_manifest.json'}:
            raise ValueError('Final manifest file inventory mismatch')
        game_data_hashes = {}
        for name in sorted(fingerprints):
            digest = hashlib.sha256()
            with z.open(name) as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b''):
                    digest.update(block)
            actual = digest.hexdigest()
            if actual != fingerprints[name]:
                raise ValueError('Final manifest fingerprint mismatch: ' + name)
            if name.split('/', 1)[0].casefold() == data_root:
                game_data_hashes[name] = actual
            if name in BANKS and actual != BANKS[name][1]:
                raise ValueError('Final authenticated bank fingerprint mismatch: ' + name)
            if name == PC_UI_PATH and actual != PC_UI_SHA:
                raise ValueError('Final authenticated PC UI fingerprint mismatch')
        verify_original_archive_family(game_data_hashes)
    return sorted(expected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('release', type=Path, nargs='?')
    parser.add_argument('pack', type=Path, nargs='?')
    parser.add_argument('--check-pack', type=Path)
    parser.add_argument('--extract-pack', type=Path)
    parser.add_argument('--output-directory', type=Path)
    parser.add_argument('--recover-from-release', type=Path)
    parser.add_argument('--output-pack', type=Path)
    parser.add_argument('--source-sha')
    parser.add_argument('--source-tree')
    parser.add_argument('--decode-pc-ui', type=Path)
    parser.add_argument('--output-pc-ui', type=Path)
    parser.add_argument('--pc-ui-bank', type=Path)
    parser.add_argument('--game-root', type=Path)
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
    if args.extract_pack:
        if not args.output_directory:
            parser.error('--extract-pack requires --output-directory')
        names = extract_verified_pack(args.extract_pack, args.output_directory)
        print('[HULK/PRIVATE-PACK] Extracted authenticated EoR source banks: ' + ', '.join(names))
        return
    if args.output_directory:
        parser.error('--output-directory requires --extract-pack')
    if args.check_pack:
        verified_pack(args.check_pack)
        print('[HULK/PRIVATE-PACK] All six required banks authenticated before compilation')
        return
    if not args.release or not args.pack:
        parser.error('release and pack are required')
    if not args.game_root:
        parser.error('final private game ZIP requires --game-root')
    append_private_pack(args.release, args.pack, args.source_sha, args.source_tree, args.pc_ui_bank,
                        game_root=args.game_root, embedded_guest_sync=args.embedded_guest_sync)
    print('[HULK/PRIVATE-PACK] All six authenticated EoR banks included in private release')


if __name__ == '__main__':
    main()
