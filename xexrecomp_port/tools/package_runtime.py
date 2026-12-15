#!/usr/bin/env python3
"""Build a private single-executable static USA guest runtime ZIP from a Windows build."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import zipfile

# The USA global resource index pins the matching game-data tree.
USA_INDEX_SHA256 = 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'

# Exact private EoR bank bytes that the native Vulkan host resolves beside the EXE.
EOR_SOURCE_FILES = {
    'hulk_shader_bank.bin': (32662388, '994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20'),
    'HEORMAT2.bin': (187000, 'a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d'),
    'HEORREF1.bin': (353208, '1e41834cbf8047fa69cac92a65db5bc1ba157956905d18041f85a473d0a896a1'),
    'HEORSMP1.bin': (598192, '59e304eb096793fc26c2af77a1e8f59ea78b8217405e6f0fb533491690cb72c1'),
    'HEORVRT1.bin': (373984, '82064e54dd6ca98796b08cc92b1f7063321d8e4ca4386bfe861e4569d54f22cd'),
    'HEORCND1.bin': (501060, 'f58d3346f23816d67b40b68e1a770febc96ea85a55be14d35e78e7803bcee123'),
    'HEORPCU1.bin': (143756, 'f5a12728f15536fd4c91bf0da8af38ef80c78c2c3fdf583ef2deb9cc71c1703e'),
}


def package(build, crt, project, output, revision, eor_source, assets_source=None, allow_unbundled_assets=False):
    if not re.fullmatch(r'[0-9a-f]{40}', revision):
        raise ValueError('Expected exact source commit SHA')
    # A sidecar game DLL or ReX/Xenos runtime means the static single-EXE
    # configuration was not used. Do not silently publish a mixed package.
    forbidden = ('HulkXexNative.exe', 'HulkXexNative.dll', 'HulkXexNative_code.dll',
                 'HulkXexNative.lib', 'incredible_hulk.dll', 'rexruntime.dll', 'rexgpu-xenos.dll')
    present = [name for name in forbidden if (build / name).exists()]
    if present:
        raise ValueError('Single-executable build contains forbidden sidecars: ' + ', '.join(present))
    game_images = sorted(
        path.relative_to(build).as_posix()
        for path in build.rglob('*')
        if path.is_file() and not path.is_symlink() and
           path.suffix.casefold() in {'.xex', '.xbe'}
    )
    if game_images:
        raise ValueError('Runtime build tree still contains game image files: ' + ', '.join(game_images))

    files = {}

    def add(name, path):
        if name in files or not path.is_file() or path.is_symlink() or path.stat().st_size == 0:
            raise ValueError(f'Missing, duplicate or invalid runtime member: {name}')
        files[name] = path

    for name in ('incredible_hulk.exe', 'dxcompiler.dll', 'dxil.dll', 'FFmpeg-LICENSE.txt'):
        add(name, build / name)
    for pattern in ('avcodec-*.dll', 'avutil-*.dll', 'swresample-*.dll'):
        matches = sorted(build.glob(pattern))
        if len(matches) != 1:
            raise ValueError(f'Expected exactly one {pattern}')
        add(matches[0].name, matches[0])
    for name in ('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'):
        add(name, crt / name)
    add('LICENSE.upstream.txt', project / 'LICENSE.upstream.txt')
    add('NATIVEPC-RUNTIME-README.txt', project / 'NATIVEPC-RUNTIME-README.txt')
    add('incredible_hulk.toml', project.parent / 'native_port' / 'incredible_hulk.toml')

    assets_files = []
    if assets_source is None:
        if not allow_unbundled_assets:
            raise ValueError('USA game data not supplied; explicit executable-only candidate mode is required')
    else:
        assets_root = Path(assets_source)
        if assets_root.is_symlink() or not assets_root.is_dir():
            raise ValueError('Authenticated USA game-data directory is missing')
        assets_files = sorted(path for path in assets_root.rglob('*') if path.is_file() or path.is_symlink())
        if not assets_files:
            raise ValueError('Authenticated USA game-data directory is empty')
        usa_index_verified = False
        folded_asset_names = set()
        for path in assets_files:
            if path.is_symlink() or not path.is_file() or path.stat().st_size == 0:
                raise ValueError('Game-data tree contains a symlink, special or empty file')
            relative = PurePosixPath(path.relative_to(assets_root).as_posix())
            if relative.is_absolute() or any(part in ('', '.', '..') for part in relative.parts):
                raise ValueError('Unsafe relative game-data path')
            if ':' in relative.as_posix() or chr(92) in relative.as_posix():
                raise ValueError('Unsafe Windows game-data path')
            if relative.suffix.casefold() in {'.xex', '.xbe', '.iso', '.xiso'}:
                raise ValueError('Game-data tree contains an Xbox executable or disc image: ' + relative.as_posix())
            archive_name = 'assets/' + relative.as_posix()
            folded = archive_name.casefold()
            if folded in folded_asset_names:
                raise ValueError('Case-insensitive duplicate game-data path: ' + archive_name)
            folded_asset_names.add(folded)
            if relative.name.casefold() == 'index.ind':
                with path.open('rb') as stream:
                    actual_index = hashlib.file_digest(stream, 'sha256').hexdigest()
                if actual_index == USA_INDEX_SHA256:
                    usa_index_verified = True
            add(archive_name, path)
        if not usa_index_verified:
            raise ValueError('Bundled game-data tree has no pinned USA INDEX.IND')

    source_root = Path(eor_source)
    if source_root.is_symlink() or not source_root.is_dir():
        raise ValueError('Authenticated EoR source bank directory is missing')
    actual_names = {path.name for path in source_root.iterdir() if path.is_file() and not path.is_symlink()}
    if actual_names != set(EOR_SOURCE_FILES) or any(path.is_dir() or path.is_symlink() for path in source_root.iterdir()):
        raise ValueError('EoR source directory contains missing or unexpected bank files')
    for name, (expected_size, expected_sha) in EOR_SOURCE_FILES.items():
        path = source_root / name
        if not path.is_file() or path.is_symlink() or path.stat().st_size != expected_size:
            raise ValueError(f'Invalid EoR source bank size or type: {name}')
        with path.open('rb') as stream:
            actual_sha = hashlib.file_digest(stream, 'sha256').hexdigest()
        if actual_sha != expected_sha:
            raise ValueError(f'Authenticated EoR source bank fingerprint mismatch: {name}')
        add('eor_source/' + name, path)

    # Never traverse compiler tools, generated sources, the original XEX or
    # private build roots. The translated PPC guest is already in the EXE.
    hashes = {}
    for name, path in files.items():
        with path.open('rb') as stream:
            hashes[name] = hashlib.file_digest(stream, 'sha256').hexdigest()
    manifest = {
        'revision': revision,
        'status': ('single-executable USA 6534 static PPC runtime with linked EoR Vulkan host and fingerprint-verified USA game data; gameplay parity not yet certified' if assets_files else 'executable-only CI candidate; USA game-data archives are not bundled and the game cannot launch until assets/Data is supplied'),
        'assets_files': len(assets_files),
        'usa_index_sha256': (USA_INDEX_SHA256 if assets_files else None),
        'sha256': hashes,
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_suffix('.tmp')
    try:
        with zipfile.ZipFile(temp, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=4) as z:
            for name, path in sorted(files.items()):
                z.write(path, name)
            if not assets_files:
                z.writestr('assets/', '')
            z.writestr('NATIVEPC-MANIFEST.json', json.dumps(manifest, indent=2) + '\n')
        with zipfile.ZipFile(temp) as z:
            expected_members = set(files) | {'NATIVEPC-MANIFEST.json'}
            if not assets_files:
                expected_members.add('assets/')
            if z.testzip() or set(z.namelist()) != expected_members:
                raise ValueError('NativePC runtime archive verification failed')
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)
    print(f'NativePC runtime archive: {len(files)} allowlisted files, {output.stat().st_size} bytes')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('build', 'crt', 'project', 'output'):
        p.add_argument('--' + name, type=Path, required=True)
    p.add_argument('--revision', required=True)
    p.add_argument('--eor-source', type=Path, required=True)
    p.add_argument('--assets-source', type=Path)
    p.add_argument('--allow-unbundled-assets', action='store_true')
    a = p.parse_args()
    package(a.build, a.crt, a.project, a.output, a.revision, a.eor_source, a.assets_source,
            allow_unbundled_assets=a.allow_unbundled_assets)


if __name__ == '__main__':
    main()
