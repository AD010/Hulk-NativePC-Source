"""Install a private PC resource preview and verified Win32 ASI as one transaction."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import struct
import subprocess
import tempfile
import uuid
import pc_source_identity as source_identity

EXE_SHA = '6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
MODULES = ('HulkPC.asi', 'dinput8.dll', 'HulkPC.ini')
ARCS = {'MODELS.ARC', 'SHADEREF.ARC', 'TEXTURES.ARC'}
PREVIEW_INI = 'HulkPC.resource-preview.ini'
LEDGER = 'HulkPC-resource-install-v1'


def digest(path):
    with path.open('rb') as f:
        h = hashlib.sha256()
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def plain(path, directory=False):
    info = path.lstat()
    require(not stat.S_ISLNK(info.st_mode) and not
            (getattr(info, 'st_file_attributes', 0) & 0x400), 'reparse point: ' + str(path))
    require(stat.S_ISDIR(info.st_mode) if directory else stat.S_ISREG(info.st_mode),
            'unexpected file type: ' + str(path))


def read_json(path):
    plain(path)
    return json.loads(path.read_text(encoding='utf-8-sig'))


def entry(root, name):
    p = root / name
    plain(p)
    return {'path': name, 'sha256': digest(p)}


def sidecar_files(root):
    plain(root, True)
    names = []
    for p in root.iterdir():
        if p.name in ('Data', 'textures', 'shaders'):
            plain(p, True)
            for file in p.iterdir():
                plain(file)
                name = file.name
                require((p.name == 'Data' and name in ARCS | {'index.ind'}) or
                        (p.name == 'textures' and re.fullmatch(r'[0-9a-f]{64}\.dds', name)) or
                        (p.name == 'shaders' and re.fullmatch(r'PS_[0-9a-f]{64}\.bin', name)),
                        'unexpected resource file: ' + str(file))
                names.append(p.name + '/' + name)
        else:
            require(p.name in ('HulkBridge.map', 'world_report.json'),
                    'unexpected resource entry: ' + str(p))
            plain(p)
            names.append(p.name)
    require(len(names) == len(set(n.casefold() for n in names)), 'duplicate resource path')
    data = {n[5:] for n in names if n.startswith('Data/')}
    if data or 'HulkBridge.map' in names or 'world_report.json' in names:
        require('HulkBridge.map' in names and 'world_report.json' in names and
                'index.ind' in data and bool(data - {'index.ind'}), 'incomplete world package')
        map_file = root / 'HulkBridge.map'
        require(map_file.stat().st_size < 128, 'oversized world map')
        raw = map_file.read_bytes()
        lines = raw.split(b'\n')
        require(len(raw) < 128 and lines[-1] == b'' and
                lines[:2] == [b'HULKBRIDGE-PC-world-v1', b'index.ind'] and
                len(lines[2:-1]) == len(data) - 1 and
                set(lines[2:-1]) == {n.encode('ascii') for n in data - {'index.ind'}},
                'world map/archive mismatch')
    require(bool(names), 'empty resource package')
    return [entry(root, n) for n in sorted(names)]


def preview_files(root):
    return [entry(root, PREVIEW_INI)] + [dict(path='HulkBridge/' + r['path'], sha256=r['sha256'])
                                           for r in sidecar_files(root / 'HulkBridge')]


def check_game(game):
    plain(game, True)
    plain(game / 'HULK.EXE')
    require(digest(game / 'HULK.EXE') == EXE_SHA, 'wrong original HULK.EXE')


def x86_dll(path):
    with path.open('rb') as f:
        header = f.read(64)
        if len(header) != 64 or header[:2] != b'MZ':
            return False
        off, = struct.unpack_from('<I', header, 60)
        f.seek(off)
        pe = f.read(26)
    return (len(pe) == 26 and pe[:4] == b'PE\0\0' and
            struct.unpack_from('<H', pe, 4)[0] == 0x14c and
            bool(struct.unpack_from('<H', pe, 22)[0] & 0x2000) and
            struct.unpack_from('<H', pe, 24)[0] == 0x10b)


def candidate_files(candidate):
    report = read_json(candidate / 'manifest.json')
    actual = [entry(candidate, n) for n in MODULES]
    require(report.get('architecture') == 'PE32/i386' and
            report.get('build_tests') == 'CTest succeeded in Release' and
            report.get('visual_game_acceptance') is False and
            sorted(report.get('files', []), key=lambda r: r['path']) == sorted(actual, key=lambda r: r['path']) and
            all(x86_dll(candidate / n) for n in MODULES[:2]), 'unverified Win32 candidate')
    return actual


def prior_module_known(game, name, sha):
    for backup in game.glob('HulkPC_backup_*'):
        try:
            plain(backup, True)
            r = read_json(backup / 'restore.json')
            if (r.get('format') in ('HulkPC-ASI-backup-v1', LEDGER) and
                r.get('exe_sha256') == EXE_SHA and Path(r['game_dir']).resolve() == game and
                any(e['path'] == name and e['installed_sha256'] == sha for e in r['files'])):
                return True
        except (OSError, ValueError, KeyError, TypeError):
            continue
    return False


def exists(path):
    return path.exists() or path.is_symlink()


def transaction(moves):
    """Rename on the game volume, retaining originals until every move succeeds."""
    done = []
    try:
        for source, target in moves:
            require(not exists(target), 'target already exists: ' + str(target))
            source.rename(target)
            done.append((source, target))
    except BaseException:
        for source, target in reversed(done):
            require(not exists(source), 'rollback conflict; retain backup/staging: ' + str(source))
            target.rename(source)
        raise


def install(candidate, preview, game):
    candidate, preview, game = (Path(p).resolve() for p in (candidate, preview, game))
    check_game(game)
    compiled = candidate_files(candidate)
    report = read_json(preview / 'resource_preview.json')
    files = preview_files(preview)
    require(report.get('format') == 'HulkPC-resource-preview-v1' and
            report.get('live_game_verified') is False and report.get('installed') is False and
            report.get('files') == files, 'resource preview manifest mismatch; regenerate preview')
    required = source_identity.required_sources(files)
    source_pins = report.get('source_files')
    pc_data = game / 'Data'
    source_identity.verify(pc_data / 'index.ind', pc_data, required, source_pins)
    for name in ('HulkBridge.asi', 'HulkShader.asi'):
        require(not exists(game / name), 'remove legacy module using its original backup first: ' + name)
    old = []
    for row in compiled:
        name = row['path']
        path = game / name
        if exists(path):
            plain(path)
            sha = digest(path)
            require(name == 'HulkPC.ini' or sha == row['sha256'] or prior_module_known(game, name, sha),
                    'unknown existing module: ' + name)
        else:
            sha = None
        old.append({'path': name, 'had_original': sha is not None, 'original_sha256': sha,
                    'installed_sha256': files[0]['sha256'] if name == 'HulkPC.ini' else row['sha256']})
    had_sidecar = exists(game / 'HulkBridge')
    if had_sidecar:
        plain(game / 'HulkBridge', True)
    # Copy and verify all new bytes before renaming any installed file.
    stage = Path(tempfile.mkdtemp(prefix='.hulkpc-stage-', dir=game))
    backup = game / ('HulkPC_backup_' + uuid.uuid4().hex)
    try:
        for row in old:
            name = row['path']
            shutil.copyfile(preview / PREVIEW_INI if name == 'HulkPC.ini' else candidate / name, stage / name)
            require(digest(stage / name) == row['installed_sha256'], 'module changed during staging')
        for row in files[1:]:
            dst = stage / row['path']
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(preview / row['path'], dst)
            require(digest(dst) == row['sha256'], 'resource changed during staging')
        resources = sidecar_files(stage / 'HulkBridge')
        require(resources == [dict(path=r['path'][len('HulkBridge/'):], sha256=r['sha256']) for r in files[1:]],
                'staged resource mismatch')
        # Copying large ARCs can take time. Recheck before touching installed
        # modules or moving the existing sidecar into a backup.
        source_identity.verify(pc_data / 'index.ind', pc_data, required, source_pins)
    except BaseException:
        shutil.rmtree(stage)
        raise
    backup.mkdir()
    ledger = {'format': LEDGER, 'game_dir': str(game), 'exe_sha256': EXE_SHA,
              'files': old, 'had_resource_dir': had_sidecar, 'resources': resources}
    pending = backup / 'pending.json'
    pending.write_text(json.dumps(ledger, indent=2) + '\n', encoding='utf-8')
    names = ('HulkBridge',) + MODULES
    # Recheck originals before changing any of them.
    for row in old:
        path = game / row['path']
        require(exists(path) == row['had_original'] and
                (not row['had_original'] or digest(path) == row['original_sha256']), 'installed file changed')
    require(exists(game / 'HulkBridge') == had_sidecar, 'resource directory changed')
    transaction([(game / n, backup / n) for n in names if exists(game / n)] +
                [(stage / n, game / n) for n in names] +
                [(pending, backup / 'restore.json')])
    stage.rmdir()
    return backup


def restore(backup):
    backup = Path(backup).resolve()
    r = read_json(backup / 'restore.json')
    game = Path(r['game_dir']).resolve()
    require(r.get('format') == LEDGER and r.get('exe_sha256') == EXE_SHA and
            backup.parent == game and backup.name.startswith('HulkPC_backup_') and
            [e['path'] for e in r['files']] == list(MODULES), 'invalid resource backup')
    check_game(game)
    for row in r['files']:
        name = row['path']
        require(entry(game, name)['sha256'] == row['installed_sha256'], 'installed module changed: ' + name)
        if row['had_original']:
            require(entry(backup, name)['sha256'] == row['original_sha256'], 'original backup changed: ' + name)
    require(sidecar_files(game / 'HulkBridge') == r['resources'], 'installed resources changed; keep user edits')
    if r['had_resource_dir']:
        plain(backup / 'HulkBridge', True)
    stage = Path(tempfile.mkdtemp(prefix='.hulkpc-restore-', dir=game))
    names = ('HulkBridge',) + MODULES
    originals = (['HulkBridge'] if r['had_resource_dir'] else []) + [e['path'] for e in r['files'] if e['had_original']]
    transaction([(game / n, stage / n) for n in names] + [(backup / n, game / n) for n in originals])
    shutil.rmtree(stage)
    (backup / 'restore.json').rename(backup / 'restored.json')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    p = sub.add_parser('install')
    for name in ('candidate', 'preview', 'game'):
        p.add_argument('--' + name, required=True, type=Path)
    p = sub.add_parser('restore')
    p.add_argument('--backup', required=True, type=Path)
    a = parser.parse_args()
    require(os.name == 'nt', 'install only on Windows using Install-PC-ASI.ps1 with the game closed')
    # The supported PS1 entry also checks for a running HULK.EXE.
    tasklist = Path(os.environ['SystemRoot']) / 'System32' / 'tasklist.exe'
    running = subprocess.run([str(tasklist), '/FI', 'IMAGENAME eq HULK.EXE', '/FO', 'CSV', '/NH'],
                             capture_output=True, text=True, errors='replace', check=True)
    require(not any(row and row[0].casefold() == 'hulk.exe' for row in csv.reader(running.stdout.splitlines())),
            'close HULK.EXE before installing or restoring')
    if a.command == 'install':
        print('Private resource candidate installed; backup:', install(a.candidate, a.preview, a.game))
    else:
        restore(a.backup)
        print('Original modules and sidecar restored.')


if __name__ == '__main__':
    main()
