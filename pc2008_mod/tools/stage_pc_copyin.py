"""Stage a private, direct Data/ replacement candidate; never modify the game."""
import argparse
import configparser
import json
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'bridge' / 'tools'))
from install_pc_resources import candidate_files, plain, EXE_SHA
import stage_category7_resources as common
from stage_category10_resources import PINS

ORIGINAL_INDEX_SHA = '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
GEOMETRY = {'HSM3GIX1.bin': 'ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92',
            'geometry.bin': '90f843fa070099afe1f6d32b81838fa0d1b096765e910632797695a8076b9889'}


def check_delta(original, replacement):
    common.need(list(original) == list(replacement), 'index group order changed')
    changed = {g for g in original if original[g] != replacement[g]}
    common.need(changed <= set(common.GROUPS.values()), 'index changes group without replacement ARC')
    for group in changed:
        common.need(set(original[group]) <= set(replacement[group]), 'original resource ID removed: ' + group)
    return sorted(changed)


def profile(src, dst):
    config = configparser.ConfigParser(interpolation=None, strict=True)
    config.optionxform = str
    with src.open(encoding='utf-8-sig') as f:
        config.read_file(f)
    # Direct replacement does not need redirect hooks or on-demand Xbox assets.
    # Deliberately do not enable unverified rendering or simulation features.
    for section, options in {'ResourceBridge': {'EnableResourceBridge': '0', 'DirectDataGeneration': '10'},
        'Graphics': {'EnableXboxTextureCache': '0', 'EnableXboxArchiveTextures': '0',
                     'EnableXboxPersistentTextureCache': '0', 'EnableXboxSameResolutionTextures': '0',
                     'ExperimentalSharedSM3Draw': '0', 'ExperimentalWorldOwnerCapture': '0',
                     'ExperimentalRepairTimeOfDayBlend': '0',
                     'ExperimentalDayNightCycleMinutes': '0', 'ExperimentalDayNightCycleAfterAuthoredTime': '0'}}.items():
        if not config.has_section(section): config.add_section(section)
        for name, value in options.items():
            matches = [k for k in config[section] if k.casefold() == name.casefold()]
            common.need(len(matches) <= 1, 'duplicate case-insensitive INI key: ' + name)
            for k in matches: config.remove_option(section, k)
            config[section][name] = value
    with dst.open('w', encoding='ascii', newline='\n') as f: config.write(f, space_around_delimiters=False)


def stage(source, original_index, candidate, output, geometry=None):
    source, original_index, candidate, output = map(lambda p: Path(p).resolve(), (source, original_index, candidate, output))
    geometry = Path(geometry).resolve() if geometry is not None else None
    root = Path(__file__).resolve().parents[2]
    inputs = (source, original_index, candidate) + ((geometry,) if geometry is not None else ())
    common.need(not output.exists() and not output.is_symlink() and output != root and root not in output.parents and
                all(output != p and p not in output.parents and output not in p.parents for p in inputs), 'fresh private output required')
    common.need(not any((p / 'HULK.EXE').exists() or (p / 'Hulk.exe').exists() for p in output.parents), 'not a game directory')
    plain(source, True); plain(candidate, True); plain(original_index)
    common.need(common.digest(original_index) == ORIGINAL_INDEX_SHA, 'wrong original PC index')
    original = common.index(original_index.read_bytes())
    files = {n: source / n for n in PINS}
    for name, path in files.items():
        plain(path); common.need(common.digest(path) == PINS[name], 'generation SHA mismatch: ' + name)
    replacement = common.index(files['index.ind'].read_bytes())
    changed = check_delta(original, replacement)
    common.need(len(replacement['Models']) == 2221 and len(replacement['QuickDatas']) == 2381 and
                len(replacement['Textures']) == 7305 and len(replacement['Datasets']) == 995, 'Category 10 census')
    for name, group in common.GROUPS.items(): common.validate_arc(files[name], replacement[group])
    modules = candidate_files(candidate)
    if geometry is not None:
        plain(geometry, True)
        for name, pin in GEOMETRY.items():
            plain(geometry / name); common.need(common.digest(geometry / name) == pin, 'geometry SHA mismatch: ' + name)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.hulk-copyin-', dir=output.parent) as tmp:
        stage_root = Path(tmp) / 'candidate'; data = stage_root / 'Data'; data.mkdir(parents=True)
        inventory = {}
        def copy(src, relative, pin):
            dst = stage_root / relative; dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
            common.need(common.digest(dst) == pin, 'copy SHA mismatch: ' + relative)
            inventory[relative] = pin
        for name, path in files.items(): copy(path, 'Data/' + name, PINS[name])
        for row in modules:
            name = row['path']
            if name == 'HulkPC.ini':
                common.need(common.digest(candidate / name) == row['sha256'], 'INI changed')
                profile(candidate / name, stage_root / name)
                inventory[name] = common.digest(stage_root / name)
            else: copy(candidate / name, name, row['sha256'])
        if geometry is not None:
            for name, pin in GEOMETRY.items(): copy(geometry / name, 'HulkBridge/SM3/' + name, pin)
        for name, group in common.GROUPS.items(): common.validate_arc(data / name, replacement[group])
        report = dict(format='HulkPC-direct-copyin-candidate-v1', original_exe_sha256=EXE_SHA,
                      original_index_sha256=ORIGINAL_INDEX_SHA, changed_groups=changed,
                      files=inventory, geometry_included=geometry is not None,
                      geometry_draw_enabled=False, source_breakable_direct_closure=162, source_breakable_total=818,
                      offline_validated=True, runtime_verified=False, installation_approved=False)
        (stage_root / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
        common.need(not output.exists(), 'output already exists')
        stage_root.rename(output)
    return report


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for n in ('source', 'original-index', 'candidate', 'output'): p.add_argument('--' + n, type=Path, required=True)
    p.add_argument('--geometry', type=Path)
    print(json.dumps(stage(**vars(p.parse_args())), indent=2))
