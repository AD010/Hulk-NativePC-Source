#!/usr/bin/env python3
"""Mandatory Windows software Vulkan RECTLIST readback before the full game build.

Use only the authenticated private EoR pack and the previously reviewed cloud
QA driver distribution. No game files, shader bytes or logs are published.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import urllib.request
import zipfile


MESA_URL = 'https://github.com/mmozeiko/build-mesa/releases/download/26.3.1/mesa-lavapipe-x64-26.3.1.7z'
MESA_SHA = 'edbf9dc491e346f725730a7cc264e16baba1a7e8df9789153bbd38fb26ab9d3d'
LOADER_URL = 'https://storage.googleapis.com/chrome-for-testing-public/131.0.6778.85/win64/chrome-win64.zip'
LOADER_SHA = '86e808f0b2d1dec9506cfd0972c39b5c7a57ed96335781de580566565ce635f2'
BANKS = ('eor_offline/hulk_shader_bank.bin', 'eor_offline/HEORMAT2.bin')
MARKER = 'RECTLIST D24 constant and slope bias readbacks passed'
D32_MARKER = 'RECTLIST D32S8 constant, slope and sub-D24-LSB bias readbacks passed'
FLOAT24_MARKER = 'Original USA fragment shader 20e4 quantization and D32S8 depth comparisons passed'
FLOAT24_RESOLVE_MARKER = 'D24FS8 native scene Clear Draw Resolve color depth stencil readback passed'
FLOAT24_RELAYOUT_MARKER = 'D24FS8 1x-4x-1x depth and stencil sample relayout readback passed'
FLOAT24_IMPLICIT_MARKER = 'D24FS8 original implicit 4x sample depth readback passed'
FLOAT24_INACTIVE_MARKER = 'D24FS8 bound but inactive 4x depth preserves original color Draw readback passed'


def authenticated_download(url, path, sha):
    with urllib.request.urlopen(url, timeout=120) as response, path.open('wb') as out:
        shutil.copyfileobj(response, out, length=1024 * 1024)
    with path.open('rb') as f:
        if hashlib.file_digest(f, 'sha256').hexdigest() != sha:
            raise RuntimeError('Pinned Vulkan distribution fingerprint mismatch')


def successful_readback(returncode, output):
    return (returncode == 0 and MARKER in output.splitlines()
            and D32_MARKER in output.splitlines()
            and FLOAT24_MARKER in output.splitlines()
            and FLOAT24_RESOLVE_MARKER in output.splitlines()
            and FLOAT24_RELAYOUT_MARKER in output.splitlines()
            and FLOAT24_IMPLICIT_MARKER in output.splitlines()
            and FLOAT24_INACTIVE_MARKER in output.splitlines()
            and re.search(r'llvmpipe|lavapipe', output, re.IGNORECASE) is not None
            and re.search(r'Validation Error|SYNC-HAZARD-', output) is None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--pack', type=Path, required=True)
    parser.add_argument('--log', type=Path, required=True)
    args = parser.parse_args()
    if os.name != 'nt':
        raise RuntimeError('The reviewed Lavapipe fixture requires Windows')
    from stage_hulk_private_eor_pack import verified_pack
    data = verified_pack(args.pack)
    exe = args.exe.resolve(strict=True)
    log = args.log.resolve()
    log.parent.mkdir(parents=True, exist_ok=True)
    seven_zip = shutil.which('7z.exe')
    if not seven_zip:
        raise RuntimeError('7z.exe required for pinned Vulkan distribution')
    with tempfile.TemporaryDirectory(prefix='hulk-rectlist-qa-') as temp:
        root = Path(temp)
        mesa = root / 'mesa'
        mesa.mkdir()
        archive = root / 'mesa.7z'
        authenticated_download(MESA_URL, archive, MESA_SHA)
        subprocess.run([seven_zip, 'x', '-y', '-o' + str(mesa), str(archive)],
                       check=True, timeout=120, stdout=subprocess.DEVNULL)
        manifest = mesa / 'lvp_icd.x86_64.json'
        if not manifest.is_file() or not (mesa / 'vulkan_lvp.dll').is_file():
            raise RuntimeError('Pinned Lavapipe ICD unavailable')
        loader_archive = root / 'loader.zip'
        authenticated_download(LOADER_URL, loader_archive, LOADER_SHA)
        with zipfile.ZipFile(loader_archive) as loader:
            (root / 'vulkan-1.dll').write_bytes(loader.read('chrome-win64/vulkan-1.dll'))
        # The test executable is linked against the same production GPU
        # library. Copy next to the authenticated loader; retain build DLL
        # search path for other linked native dependencies.
        test = root / exe.name
        shutil.copy2(exe, test)
        paths = []
        for name in BANKS:
            path = root / Path(name).name
            path.write_bytes(data[name])
            paths.append(str(path))
        env = os.environ.copy()
        env['VK_DRIVER_FILES'] = str(manifest)
        env['VK_ICD_FILENAMES'] = str(manifest)
        env['PATH'] = os.pathsep.join((str(root), str(exe.parent), env.get('PATH', '')))
        with log.open('wb') as out:
            result = subprocess.run([str(test), '--rectlist-depth-bias', *paths],
                                    cwd=root, env=env, stdout=out,
                                    stderr=subprocess.STDOUT, timeout=120, check=False)
        output = log.read_text(encoding='utf-8', errors='replace')
        if not successful_readback(result.returncode, output):
            raise RuntimeError('RECTLIST Vulkan depth bias readback was not verified; full game build blocked')
    print('[HULK/RECTLIST-GPU] Pinned Lavapipe D24/D32S8 constant, slope and fractional bias readbacks passed')


if __name__ == '__main__':
    main()
