#!/usr/bin/env python3
"""Build and verify the single-executable Windows Data/ + USA XEXRecomp + EoR Vulkan package."""
import argparse, hashlib, json, re, zipfile
from pathlib import Path, PurePosixPath

USA_INDEX_SHA256 = 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
EOR_SOURCE_FILES = {
    'hulk_shader_bank.bin': (32662388, '994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20'),
    'HEORMAT2.bin': (187000, 'a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d'),
    'HEORREF1.bin': (353208, '1e41834cbf8047fa69cac92a65db5bc1ba157956905d18041f85a473d0a896a1'),
    'HEORSMP1.bin': (598192, '59e304eb096793fc26c2af77a1e8f59ea78b8217405e6f0fb533491690cb72c1'),
    'HEORVRT1.bin': (373984, '82064e54dd6ca98796b08cc92b1f7063321d8e4ca4386bfe861e4569d54f22cd'),
    'HEORCND1.bin': (501060, 'f58d3346f23816d67b40b68e1a770febc96ea85a55be14d35e78e7803bcee123'),
    'HEORPCU1.bin': (143756, 'f5a12728f15536fd4c91bf0da8af38ef80c78c2c3fdf583ef2deb9cc71c1703e'),
}
FORBIDDEN_RUNTIME_NAMES = {
    'HulkXexNative.exe', 'HulkXexNative.dll', 'HulkXexNative_code.dll',
    'HulkXexNative.lib', 'incredible_hulk.dll', 'rexruntime.dll', 'rexgpu-xenos.dll',
}
FORBIDDEN_GAME_SUFFIXES = {'.xex', '.xbe', '.iso', '.xiso'}


def sha256_file(path: Path) -> str:
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def valid_sha(value: str) -> bool:
    return isinstance(value, str) and re.fullmatch(r'[0-9a-f]{40}', value) is not None


def validate_archive_path(name: str) -> None:
    relative = PurePosixPath(name)
    if (not name or relative.is_absolute() or any(p in ('', '.', '..') for p in relative.parts)
            or ':' in name or chr(92) in name):
        raise ValueError('Unsafe archive path: ' + name)
    if relative.suffix.casefold() in FORBIDDEN_GAME_SUFFIXES:
        raise ValueError('Runtime archive contains Xbox executable or disc image: ' + name)


def sha256_file_from_zip(archive: zipfile.ZipFile, name: str) -> str:
    digest = hashlib.sha256()
    with archive.open(name) as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def verify_archive(archive_path: Path, revision: str, source_tree: str) -> list[str]:
    if not valid_sha(revision) or not valid_sha(source_tree):
        raise ValueError('Expected exact source commit and tree SHA values')
    with zipfile.ZipFile(archive_path) as archive:
        entries = archive.infolist()
        names = [entry.filename for entry in entries]
        if len(names) != len({n.casefold() for n in names}):
            raise ValueError('Duplicate archive entries (case-insensitive)')
        if any(e.is_dir() or not e.file_size for e in entries) or archive.testzip() is not None:
            raise ValueError('Runtime package contains an empty entry or failed CRC verification')
        if 'NATIVEPC-MANIFEST.json' not in names:
            raise ValueError('Runtime package has no NATIVEPC-MANIFEST.json')
        manifest = json.loads(archive.read('NATIVEPC-MANIFEST.json'))
        if (not isinstance(manifest, dict) or manifest.get('schema') != 1
                or manifest.get('source_commit') != revision
                or manifest.get('source_tree') != source_tree
                or manifest.get('gameplay_certified') is not False
                or manifest.get('runtime_status') != 'single_executable_static_xexrecomp_eor_vulkan_candidate'):
            raise ValueError('Runtime package provenance/status mismatch')
        hashes = manifest.get('sha256')
        if not isinstance(hashes, dict) or set(hashes) != set(names) - {'NATIVEPC-MANIFEST.json'}:
            raise ValueError('Runtime package SHA-256 inventory mismatch')
        required = {'incredible_hulk.exe','incredible_hulk.toml','dxcompiler.dll','dxil.dll',
                    'FFmpeg-LICENSE.txt','LICENSE.upstream.txt','NATIVEPC-RUNTIME-README.txt',
                    'msvcp140.dll','vcruntime140.dll','vcruntime140_1.dll'}
        if not required.issubset(names):
            raise ValueError('Runtime package is missing required single-EXE dependencies')
        if FORBIDDEN_RUNTIME_NAMES.intersection(names):
            raise ValueError('Runtime package contains a transitional/Xbox runtime sidecar')
        if any(PurePosixPath(n).suffix.casefold() in FORBIDDEN_GAME_SUFFIXES for n in names):
            raise ValueError('Runtime package contains an Xbox executable or disc image')
        game_data = [n for n in names if n.casefold().startswith('data/')]
        legacy_assets = [n for n in names if n.startswith('assets/')]
        if (game_data and legacy_assets) or not (game_data or legacy_assets):
            raise ValueError('Runtime package must contain one Windows Data/ game-data tree')
        if manifest.get('assets_files') != len(game_data or legacy_assets):
            raise ValueError('Runtime package USA Data inventory is empty or inconsistent')
        eor = {n.removeprefix('eor_source/') for n in names if n.startswith('eor_source/')}
        if eor != set(EOR_SOURCE_FILES):
            raise ValueError('Runtime package authenticated EoR bank inventory mismatch')
        index_verified = False
        for name in names:
            validate_archive_path(name)
            if name == 'NATIVEPC-MANIFEST.json':
                continue
            digest = sha256_file_from_zip(archive, name)
            if digest != hashes[name]:
                raise ValueError('Runtime package fingerprint mismatch: ' + name)
            if (name.casefold().startswith('data/') or name.startswith('assets/')) and PurePosixPath(name).name.casefold() == 'index.ind':
                index_verified |= digest == USA_INDEX_SHA256
            if name.startswith('eor_source/'):
                bank = PurePosixPath(name).name
                size, expected = EOR_SOURCE_FILES[bank]
                if archive.getinfo(name).file_size != size or digest != expected:
                    raise ValueError('Runtime package EoR bank fingerprint mismatch: ' + bank)
        if not index_verified or manifest.get('usa_index_sha256') != USA_INDEX_SHA256:
            raise ValueError('Runtime package has no authenticated USA Data/ INDEX.IND')
    return sorted(names)


def package(build: Path, crt: Path, project: Path, output: Path, revision: str,
            source_tree: str, eor_source: Path, assets_source: Path) -> None:
    if not valid_sha(revision) or not valid_sha(source_tree):
        raise ValueError('Expected exact source commit and tree SHA values')
    present = sorted(n for n in FORBIDDEN_RUNTIME_NAMES if (build / n).exists())
    if present:
        raise ValueError('Single-executable build contains forbidden sidecars: ' + ', '.join(present))
    build_images = sorted(
        path.relative_to(build).as_posix()
        for path in build.rglob('*')
        if path.is_file() and path.suffix.casefold() in FORBIDDEN_GAME_SUFFIXES
    )
    if build_images:
        raise ValueError('Runtime build tree contains forbidden game image files: ' + ', '.join(build_images[:8]))
    if not (build / 'incredible_hulk.exe').is_file():
        raise ValueError('Direct XEXRecomp build did not produce incredible_hulk.exe')
    if (build / 'HulkXexNative.exe').exists():
        raise ValueError('Internal XEXRecomp target leaked as a second product executable')
    files = {}
    def add(name: str, path: Path) -> None:
        if name in files or not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
            raise ValueError(f'Missing, duplicate or invalid runtime member: {name}')
        files[name] = path
    for name in ('incredible_hulk.exe','dxcompiler.dll','dxil.dll','FFmpeg-LICENSE.txt'):
        add(name, build / name)
    for pattern in ('avcodec-*.dll','avutil-*.dll','swresample-*.dll'):
        matches = sorted(build.glob(pattern))
        if len(matches) != 1:
            raise ValueError(f'Expected exactly one {pattern}')
        add(matches[0].name, matches[0])
    for name in ('msvcp140.dll','vcruntime140.dll','vcruntime140_1.dll'):
        add(name, crt / name)
    add('LICENSE.upstream.txt', project / 'LICENSE.upstream.txt')
    add('NATIVEPC-RUNTIME-README.txt', project / 'NATIVEPC-RUNTIME-README.txt')
    add('incredible_hulk.toml', project.parent / 'native_port' / 'incredible_hulk.toml')

    assets_root = Path(assets_source)
    if assets_root.is_symlink() or not assets_root.is_dir():
        raise ValueError('Authenticated USA game-data directory is missing')
    asset_paths = sorted(p for p in assets_root.rglob('*') if p.is_file() or p.is_symlink())
    if not asset_paths:
        raise ValueError('Authenticated USA game-data directory is empty')
    index_verified, folded = False, set()
    for path in asset_paths:
        if path.is_symlink() or not path.is_file() or path.stat().st_size == 0:
            raise ValueError('USA game-data tree contains a symlink, special or empty file')
        relative = PurePosixPath(path.relative_to(assets_root).as_posix())
        if relative.parts and relative.parts[0].casefold() in {'data', 'assets'}:
            relative = PurePosixPath(*relative.parts[1:])
        if not relative.parts:
            raise ValueError('USA game-data file has no relative Windows Data path')
        validate_archive_path(relative.as_posix())
        name = 'Data/' + relative.as_posix()
        if name.casefold() in folded:
            raise ValueError('Case-insensitive duplicate game-data path: ' + name)
        folded.add(name.casefold())
        if relative.name.casefold() == 'index.ind' and sha256_file(path) == USA_INDEX_SHA256:
            index_verified = True
        add(name, path)
    if not index_verified:
        raise ValueError('USA game-data tree has no pinned USA INDEX.IND')

    source_root = Path(eor_source)
    if source_root.is_symlink() or not source_root.is_dir():
        raise ValueError('Authenticated EoR source bank directory is missing')
    actual = {p.name for p in source_root.iterdir() if p.is_file() and not p.is_symlink()}
    if actual != set(EOR_SOURCE_FILES) or any(p.is_dir() or p.is_symlink() for p in source_root.iterdir()):
        raise ValueError('EoR source directory contains missing or unexpected bank files')
    for name, (size, expected) in EOR_SOURCE_FILES.items():
        path = source_root / name
        if not path.is_file() or path.is_symlink() or path.stat().st_size != size:
            raise ValueError(f'Invalid EoR source bank size or type: {name}')
        if sha256_file(path) != expected:
            raise ValueError(f'Authenticated EoR source bank fingerprint mismatch: {name}')
        add('eor_source/' + name, path)

    hashes = {name: sha256_file(path) for name, path in files.items()}
    manifest = {
        'schema': 1, 'source_commit': revision, 'source_tree': source_tree,
        'runtime_status': 'single_executable_static_xexrecomp_eor_vulkan_candidate',
        'gameplay_certified': False, 'assets_files': len(asset_paths),
        'usa_index_sha256': USA_INDEX_SHA256, 'sha256': hashes,
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_suffix('.tmp')
    try:
        with zipfile.ZipFile(temp, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=4) as archive:
            for name, path in sorted(files.items()):
                archive.write(path, name)
            archive.writestr('NATIVEPC-MANIFEST.json', json.dumps(manifest, indent=2, sort_keys=True) + '\n')
        verify_archive(temp, revision, source_tree)
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)
    print(f'NativePC direct runtime archive: {len(files)} allowlisted files, {output.stat().st_size} bytes')


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify-archive', type=Path)
    parser.add_argument('--revision')
    parser.add_argument('--source-tree')
    parser.add_argument('--build', type=Path)
    parser.add_argument('--crt', type=Path)
    parser.add_argument('--project', type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--eor-source', type=Path)
    parser.add_argument('--assets-source', type=Path)
    args = parser.parse_args()
    if args.verify_archive:
        if not args.revision or not args.source_tree:
            parser.error('--verify-archive requires --revision and --source-tree')
        verify_archive(args.verify_archive, args.revision, args.source_tree)
        print('[HULK/NATIVEPC-PACKAGE] Provenance, inventory, USA data and EoR bank hashes verified')
        return
    required = {
        '--revision': args.revision, '--source-tree': args.source_tree, '--build': args.build,
        '--crt': args.crt, '--project': args.project, '--output': args.output,
        '--eor-source': args.eor_source, '--assets-source': args.assets_source,
    }
    missing = [name for name, value in required.items() if value is None]
    if missing:
        parser.error('build mode requires ' + ', '.join(missing))
    package(args.build, args.crt, args.project, args.output, args.revision,
            args.source_tree, args.eor_source, args.assets_source)


if __name__ == '__main__':
    main()
