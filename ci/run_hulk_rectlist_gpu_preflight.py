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
import time
import traceback
import urllib.error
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

# Separate processes prevent an earlier GPU failure from concealing later
# failures. Every phase must independently exit successfully on Lavapipe.
PHASES = (
    ('scene', (FLOAT24_RESOLVE_MARKER,)),
    ('relayout', (FLOAT24_RELAYOUT_MARKER,)),
    ('implicit-msaa', (FLOAT24_IMPLICIT_MARKER,)),
    ('quantization', (FLOAT24_MARKER, FLOAT24_INACTIVE_MARKER)),
    ('rectlist', (MARKER, D32_MARKER)),
)


def authenticated_download(url, path, sha):
    # A transient transport failure must not leave a partially usable driver.
    partial = path.with_name(path.name + '.part')
    try:
        for attempt in range(3):
            try:
                with urllib.request.urlopen(url, timeout=120) as response, partial.open('wb') as out:
                    shutil.copyfileobj(response, out, length=1024 * 1024)
                break
            except (urllib.error.URLError, TimeoutError, ConnectionError) as error:
                partial.unlink(missing_ok=True)
                retryable = not isinstance(error, urllib.error.HTTPError) or error.code in (408, 429) or 500 <= error.code < 600
                if not retryable or attempt == 2:
                    raise
                time.sleep(2 ** attempt)
        with partial.open('rb') as f:
            if hashlib.file_digest(f, 'sha256').hexdigest() != sha:
                raise RuntimeError('Pinned Vulkan distribution fingerprint mismatch')
        partial.replace(path)
    finally:
        partial.unlink(missing_ok=True)


def normalized_gpu_output(output):
    # Diligent writes ANSI SGR color/reset codes even to redirected stdout.
    # Strip only SGR sequences; never suppress error text or accept substrings.
    return re.sub(r'\x1b\[[0-9;]*m', '', output)


def has_required_marker(output, marker):
    lines = normalized_gpu_output(output).splitlines()
    if marker in lines:
        return True
    # The sample-relayout fixture emits one successful line per image size,
    # formatted as "<width>x<height>: <marker>". Accept only that exact
    # dimension prefix; a generic substring match could hide a failed test.
    return (marker == FLOAT24_RELAYOUT_MARKER
            and any(re.fullmatch(r'\d+x\d+: ' + re.escape(marker), line)
                    for line in lines))


def successful_readback(returncode, output):
    required = (MARKER, D32_MARKER, FLOAT24_MARKER, FLOAT24_RESOLVE_MARKER,
                FLOAT24_RELAYOUT_MARKER, FLOAT24_IMPLICIT_MARKER,
                FLOAT24_INACTIVE_MARKER)
    return (returncode == 0
            and all(has_required_marker(output, marker) for marker in required)
            and re.search(r'llvmpipe|lavapipe', output, re.IGNORECASE) is not None
            and re.search(r'Validation Error|SYNC-HAZARD-', output) is None)

def record_stage(log, stage):
    with log.open('a', encoding='utf-8') as out:
        out.write(f'\n[RECTLIST STAGE] {stage}\n')

def run_readback_phases(test, paths, root, env, log):
    results = []
    combined = []
    for phase, markers in PHASES:
        record_stage(log, 'GPU-' + phase)
        gpu_output = root / ('gpu-' + phase + '.log')
        returncode = -1
        try:
            with gpu_output.open('wb') as out:
                result = subprocess.run([str(test), '--rectlist-depth-bias', *paths, phase],
                                        cwd=root, env=env, stdout=out,
                                        stderr=subprocess.STDOUT, timeout=120, check=False)
                returncode = result.returncode
        except (OSError, subprocess.TimeoutExpired):
            with log.open('a', encoding='utf-8') as out:
                traceback.print_exc(file=out)
        finally:
            if gpu_output.is_file():
                with log.open('ab') as out, gpu_output.open('rb') as raw:
                    shutil.copyfileobj(raw, out)
        output = gpu_output.read_text(encoding='utf-8', errors='replace') if gpu_output.is_file() else ''
        output = normalized_gpu_output(output)
        combined.append(output)
        missing = [marker for marker in markers if not has_required_marker(output, marker)]
        passed = (returncode == 0 and not missing
                  and re.search(r'llvmpipe|lavapipe', output, re.IGNORECASE) is not None
                  and re.search(r'Validation Error|SYNC-HAZARD-', output) is None)
        results.append((phase, passed))
        with log.open('a', encoding='utf-8') as out:
            out.write(f'\n[GPU PHASE RESULT] {phase}: {"PASS" if passed else "FAIL"}; exit {returncode}\n')
            for marker in missing:
                out.write(f'Missing required marker: {marker}\n')
    # Keep a compact summary at the end of the bounded private text mirror.
    # The original seven-marker aggregate check remains mandatory as well.
    aggregate = successful_readback(0 if all(ok for _, ok in results) else 1, '\n'.join(combined))
    if not aggregate and all(ok for _, ok in results):
        results.append(('aggregate', False))
    with log.open('a', encoding='utf-8') as out:
        for phase, passed in results:
            out.write(f'[GPU SUMMARY] {phase}: {"PASS" if passed else "FAIL"}\n')
    return results


def run_preflight(args, log, stage):
    def enter(name):
        stage[0] = name
        record_stage(log, name)

    enter('authenticate-pack')
    if os.name != 'nt':
        raise RuntimeError('The reviewed Lavapipe fixture requires Windows')
    from stage_hulk_private_eor_pack import verified_pack
    data = verified_pack(args.pack)
    enter('locate-executable-and-extractor')
    exe = args.exe.resolve(strict=True)
    seven_zip = shutil.which('7z.exe')
    if not seven_zip:
        raise RuntimeError('7z.exe required for pinned Vulkan distribution')
    with tempfile.TemporaryDirectory(prefix='hulk-rectlist-qa-') as temp:
        root = Path(temp)
        mesa = root / 'mesa'
        mesa.mkdir()
        archive = root / 'mesa.7z'
        enter('download-authenticate-mesa')
        authenticated_download(MESA_URL, archive, MESA_SHA)
        enter('extract-mesa')
        with log.open('ab') as out:
            subprocess.run([seven_zip, 'x', '-y', '-o' + str(mesa), str(archive)],
                           check=True, timeout=120, stdout=out, stderr=subprocess.STDOUT)
        manifest = mesa / 'lvp_icd.x86_64.json'
        if not manifest.is_file() or not (mesa / 'vulkan_lvp.dll').is_file():
            raise RuntimeError('Pinned Lavapipe ICD unavailable')
        loader_archive = root / 'loader.zip'
        enter('download-authenticate-loader')
        authenticated_download(LOADER_URL, loader_archive, LOADER_SHA)
        enter('extract-loader')
        with zipfile.ZipFile(loader_archive) as loader:
            (root / 'vulkan-1.dll').write_bytes(loader.read('chrome-win64/vulkan-1.dll'))
        enter('stage-private-banks')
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
        enter('execute-vulkan-readback')
        results = run_readback_phases(test, paths, root, env, log)
        enter('verify-readback')
        failed = [name for name, ok in results if not ok]
        if failed:
            raise RuntimeError('RECTLIST Vulkan phases failed: ' + ', '.join(failed)
                               + '; full game build blocked')
    enter('passed')
    print('[HULK/RECTLIST-GPU] Pinned Lavapipe D24/D32S8 constant, slope and fractional bias readbacks passed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--pack', type=Path, required=True)
    parser.add_argument('--log', type=Path, required=True)
    args = parser.parse_args()
    log = args.log.resolve()
    log.parent.mkdir(parents=True, exist_ok=True)
    log.write_text('', encoding='utf-8')
    stage = ['initialize']
    try:
        run_preflight(args, log, stage)
    except Exception:
        with log.open('a', encoding='utf-8') as out:
            traceback.print_exc(file=out)
        # Public logs may only contain the stage name, never private details.
        raise RuntimeError(f'RECTLIST GPU preflight failed at {stage[0]}; see private diagnostic') from None


if __name__ == '__main__':
    main()
