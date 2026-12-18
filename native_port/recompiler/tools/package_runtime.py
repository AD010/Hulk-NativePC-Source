#!/usr/bin/env python3
"""Build and verify the compact Windows NativePC executable and EoR bank package."""
import argparse, hashlib, json, re, struct, zipfile
from pathlib import Path, PurePosixPath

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



def verify_embedded_guest_image_resource(executable: bytes) -> None:
    """Verify the statically embedded USA image in the final Windows PE file.

    This checks the final EXE, not an intermediate .bin or a build declaration.
    The Windows post-link helper performs the full HULKPC01 decode; this
    independent package gate verifies the PE resource directory, exact numeric
    resource ID, type name, and serialized header.
    """
    if not isinstance(executable, (bytes, bytearray, memoryview)):
        raise ValueError('NativePC executable bytes are unavailable')
    image = memoryview(executable)

    def need(offset: int, size: int, limit: int | None = None) -> None:
        end_limit = len(image) if limit is None else min(len(image), limit)
        if offset < 0 or size < 0 or offset > end_limit or size > end_limit - offset:
            raise ValueError('PE resource structure points outside the executable')

    def u16(offset: int) -> int:
        need(offset, 2)
        return struct.unpack_from('<H', image, offset)[0]

    def u32(offset: int) -> int:
        need(offset, 4)
        return struct.unpack_from('<I', image, offset)[0]

    if len(image) < 0x40 or bytes(image[:2]) != b'MZ':
        raise ValueError('NativePC executable is not a valid DOS/PE image')
    pe_offset = u32(0x3C)
    need(pe_offset, 24)
    if bytes(image[pe_offset:pe_offset + 4]) != b'PE\0\0':
        raise ValueError('NativePC executable has no PE signature')

    coff = pe_offset + 4
    section_count = u16(coff + 2)
    optional_size = u16(coff + 16)
    if not section_count or section_count > 96:
        raise ValueError('NativePC PE section count is invalid')
    optional = coff + 20
    need(optional, optional_size)
    magic = u16(optional)
    if magic == 0x20B:
        directory_offset, directory_count_offset = 112, 108
    elif magic == 0x10B:
        directory_offset, directory_count_offset = 96, 92
    else:
        raise ValueError('NativePC PE optional-header format is unsupported')
    if optional_size < directory_offset + (3 * 8):
        raise ValueError('NativePC PE optional header omits the resource directory')
    if u32(optional + directory_count_offset) <= 2:
        raise ValueError('NativePC PE declares no resource data directory')
    resource_rva = u32(optional + directory_offset + 2 * 8)
    resource_size = u32(optional + directory_offset + 2 * 8 + 4)
    if not resource_rva or resource_size < 16 or resource_size > (768 << 20):
        raise ValueError('NativePC PE has no valid resource directory')

    section_table = optional + optional_size
    need(section_table, section_count * 40)
    sections = []
    for index in range(section_count):
        offset = section_table + index * 40
        virtual_size, virtual_address, raw_size, raw_pointer = struct.unpack_from(
            '<IIII', image, offset + 8
        )
        sections.append((virtual_address, virtual_size, raw_size, raw_pointer))

    def rva_to_offset(rva: int, size: int) -> int:
        for virtual_address, virtual_size, raw_size, raw_pointer in sections:
            if rva < virtual_address:
                continue
            delta = rva - virtual_address
            if delta <= raw_size and size <= raw_size - delta:
                file_offset = raw_pointer + delta
                need(file_offset, size)
                return file_offset
        raise ValueError('PE resource RVA is not backed by section file data')

    root = rva_to_offset(resource_rva, resource_size)

    def resource_span(relative: int, size: int) -> int:
        if relative < 0 or size < 0 or relative > resource_size or size > resource_size - relative:
            raise ValueError('PE resource directory contains an out-of-range relative offset')
        offset = root + relative
        need(offset, size)
        return offset

    def directory_entries(relative: int) -> list[tuple[int, int]]:
        offset = resource_span(relative, 16)
        named, identifiers = struct.unpack_from('<HH', image, offset + 12)
        count = named + identifiers
        if count > 8192:
            raise ValueError('PE resource directory entry count exceeds the safety bound')
        entries_offset = resource_span(relative + 16, count * 8)
        return [
            struct.unpack_from('<II', image, entries_offset + index * 8)
            for index in range(count)
        ]

    def component_name(raw_name: int) -> str | int:
        if raw_name & 0x80000000:
            relative = raw_name & 0x7FFFFFFF
            offset = resource_span(relative, 2)
            length = u16(offset)
            data_offset = resource_span(relative + 2, length * 2)
            try:
                return bytes(image[data_offset:data_offset + length * 2]).decode('utf-16le')
            except UnicodeDecodeError as exc:
                raise ValueError('PE resource type/name is not valid UTF-16') from exc
        return raw_name & 0xFFFF

    type_directory = None
    for raw_name, target in directory_entries(0):
        if component_name(raw_name) == 'HULK_PC_GUEST_IMAGE':
            if not (target & 0x80000000):
                raise ValueError('HULK_PC_GUEST_IMAGE PE resource type has no name directory')
            type_directory = target & 0x7FFFFFFF
            break
    if type_directory is None:
        raise ValueError('incredible_hulk.exe has no HULK_PC_GUEST_IMAGE PE resource type')

    name_directory = None
    for raw_name, target in directory_entries(type_directory):
        if component_name(raw_name) == 101:
            if not (target & 0x80000000):
                raise ValueError('HULK_PC_GUEST_IMAGE/101 has no language directory')
            name_directory = target & 0x7FFFFFFF
            break
    if name_directory is None:
        raise ValueError('incredible_hulk.exe has no HULK_PC_GUEST_IMAGE resource ID 101')

    data_entry = None
    for language_name, target in directory_entries(name_directory):
        if component_name(language_name) != 0:
            continue
        if target & 0x80000000:
            raise ValueError('HULK_PC_GUEST_IMAGE/101 neutral-language entry is unexpectedly nested')
        data_entry = resource_span(target, 16)
        break
    if data_entry is None:
        raise ValueError('HULK_PC_GUEST_IMAGE/101 has no neutral-language data entry')

    data_rva, data_size, _, _ = struct.unpack_from('<IIII', image, data_entry)
    if data_size < 52 or data_size > (768 << 20):
        raise ValueError('embedded USA guest image resource has an invalid size')
    data_offset = rva_to_offset(data_rva, data_size)
    header = bytes(image[data_offset:data_offset + 52])
    if header[:8] != b'HULKPC01' or struct.unpack_from('<I', header, 8)[0] != 1:
        raise ValueError('embedded USA guest image resource has an invalid HULKPC01 header')
    try:
        source_sha1 = header[12:52].decode('ascii')
    except UnicodeDecodeError as exc:
        raise ValueError('embedded USA guest image fingerprint is not ASCII') from exc
    if not valid_sha(source_sha1):
        raise ValueError('embedded USA guest image fingerprint is malformed')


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
                or manifest.get('runtime_status') != 'single_executable_static_xexrecomp_eor_vulkan_candidate_no_bundled_xbox_data'):
            raise ValueError('Runtime package provenance/status mismatch')
        hashes = manifest.get('sha256')
        if not isinstance(hashes, dict) or set(hashes) != set(names) - {'NATIVEPC-MANIFEST.json'}:
            raise ValueError('Runtime package SHA-256 inventory mismatch')
        required = {'incredible_hulk.exe','incredible_hulk.toml','dxcompiler.dll','dxil.dll',
                    'FFmpeg-LICENSE.txt','LICENSE.upstream.txt','NATIVEPC-RUNTIME-README.txt',
                    'msvcp140.dll','msvcp140_atomic_wait.dll','vcruntime140.dll','vcruntime140_1.dll'}
        if not required.issubset(names):
            raise ValueError('Runtime package is missing required single-EXE dependencies')
        try:
            verify_embedded_guest_image_resource(archive.read('incredible_hulk.exe'))
        except ValueError as error:
            raise ValueError('Runtime executable guest-image resource verification failed: ' + str(error)) from error
        if FORBIDDEN_RUNTIME_NAMES.intersection(names):
            raise ValueError('Runtime package contains a transitional/Xbox runtime sidecar')
        if any(PurePosixPath(n).suffix.casefold() in FORBIDDEN_GAME_SUFFIXES for n in names):
            raise ValueError('Runtime package contains an Xbox executable or disc image')
        if any(n.casefold().startswith(('data/', 'assets/')) for n in names):
            raise ValueError('Runtime package must not contain a copied Xbox game-data tree')
        eor = {n.removeprefix('eor_offline/') for n in names if n.startswith('eor_offline/')}
        if eor != set(EOR_SOURCE_FILES):
            raise ValueError('Runtime package authenticated EoR bank inventory mismatch')
        for name in names:
            validate_archive_path(name)
            if name == 'NATIVEPC-MANIFEST.json':
                continue
            digest = sha256_file_from_zip(archive, name)
            if digest != hashes[name]:
                raise ValueError('Runtime package fingerprint mismatch: ' + name)
            if name.startswith('eor_offline/'):
                bank = PurePosixPath(name).name
                size, expected = EOR_SOURCE_FILES[bank]
                if archive.getinfo(name).file_size != size or digest != expected:
                    raise ValueError('Runtime package EoR bank fingerprint mismatch: ' + bank)
    return sorted(names)


def package(build: Path, crt: Path, project: Path, output: Path, revision: str,
            source_tree: str, eor_source: Path) -> None:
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
    try:
        verify_embedded_guest_image_resource((build / 'incredible_hulk.exe').read_bytes())
    except ValueError as error:
        raise ValueError('Refusing to package an EXE without its authenticated USA guest image: ' + str(error)) from error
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
    for name in ('msvcp140.dll','msvcp140_atomic_wait.dll','vcruntime140.dll','vcruntime140_1.dll'):
        add(name, crt / name)
    add('LICENSE.upstream.txt', project / 'LICENSE.upstream.txt')
    add('NATIVEPC-RUNTIME-README.txt', project / 'NATIVEPC-RUNTIME-README.txt')
    add('incredible_hulk.toml', project.parent / 'incredible_hulk.toml')

    # Original Xbox DATA/ARC/IND is not part of the NativePC runtime ZIP.
    # The game-data locator currently resolves a separately installed USA root.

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
        add('eor_offline/' + name, path)

    hashes = {name: sha256_file(path) for name, path in files.items()}
    manifest = {
        'schema': 1, 'source_commit': revision, 'source_tree': source_tree,
        'runtime_status': 'single_executable_static_xexrecomp_eor_vulkan_candidate_no_bundled_xbox_data',
        'gameplay_certified': False, 'sha256': hashes,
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
    args = parser.parse_args()
    if args.verify_archive:
        if not args.revision or not args.source_tree:
            parser.error('--verify-archive requires --revision and --source-tree')
        verify_archive(args.verify_archive, args.revision, args.source_tree)
        print('[HULK/NATIVEPC-PACKAGE] Provenance, compact inventory and EoR bank hashes verified')
        return
    required = {
        '--revision': args.revision, '--source-tree': args.source_tree, '--build': args.build,
        '--crt': args.crt, '--project': args.project, '--output': args.output,
        '--eor-source': args.eor_source,
    }
    missing = [name for name, value in required.items() if value is None]
    if missing:
        parser.error('build mode requires ' + ', '.join(missing))
    package(args.build, args.crt, args.project, args.output, args.revision,
            args.source_tree, args.eor_source)


if __name__ == '__main__':
    main()
