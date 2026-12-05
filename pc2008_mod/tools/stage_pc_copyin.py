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
STAGE_PAIR_PINS = {
    'index.ind': '4329cf04b98d7010108501770ad2be1638b96655ac2633b19ceb8e13d4a81b6f',
    'MODELS.ARC': '695591b897ff27df424d5259615a611ce2bee1b2e26cb8c388ff53b5642ea909',
    'QUICKDAT.ARC': 'dcc6223826ea19d4662b8dbd888214dd636ae95de77bbd0e0652aa652718cffe',
    'HAVOKS.ARC': '8c91cc8f038f4fab2db5c0ff473a8fa458f378fa0a542ab880ea04a02391ba5c',
}
STAGE_PAIR_OWNER_BANKS = {
    'HSM3WIR2.bin': 'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5',
    'HSM3OWN4.bin': '593b5612c8d029a2c54bc3e55b176758f9a99dd9b79163120cb7c53d73c14ce0',
}


def check_delta(original, replacement):
    common.need(list(original) == list(replacement), 'index group order changed')
    changed = {g for g in original if original[g] != replacement[g]}
    common.need(changed <= set(common.GROUPS.values()), 'index changes group without replacement ARC')
    for group in changed:
        common.need(set(original[group]) <= set(replacement[group]), 'original resource ID removed: ' + group)
    return sorted(changed)


def profile(src, dst, generation=10, capture=False):
    common.need(generation in (10, 11) and (not capture or generation == 11), 'invalid capture generation')
    config = configparser.ConfigParser(interpolation=None, strict=True)
    config.optionxform = str
    with src.open(encoding='utf-8-sig') as f:
        config.read_file(f)
    # Direct replacement does not need redirect hooks or on-demand Xbox assets.
    # Deliberately do not enable unverified rendering or simulation features.
    for section, options in {'ResourceBridge': {'EnableResourceBridge': '0', 'DirectDataGeneration': str(generation)},
        'Graphics': {'EnableXboxTextureCache': '0', 'EnableXboxArchiveTextures': '0',
                     'EnableXboxPersistentTextureCache': '0', 'EnableXboxSameResolutionTextures': '0',
                     'ExperimentalSharedSM3Draw': '0', 'ExperimentalWorldOwnerCapture': str(int(capture)),
                     'ExperimentalRepairTimeOfDayBlend': '0',
                     'ExperimentalDayNightCycleMinutes': '0', 'ExperimentalDayNightCycleAfterAuthoredTime': '0'}}.items():
        if not config.has_section(section): config.add_section(section)
        for name, value in options.items():
            matches = [k for k in config[section] if k.casefold() == name.casefold()]
            common.need(len(matches) <= 1, 'duplicate case-insensitive INI key: ' + name)
            for k in matches: config.remove_option(section, k)
            config[section][name] = value
    with dst.open('w', encoding='ascii', newline='\n') as f: config.write(f, space_around_delimiters=False)


def stage(source, original_index, candidate, output, geometry=None, stage_pair=None, owner_banks=None):
    source, original_index, candidate, output = map(lambda p: Path(p).resolve(), (source, original_index, candidate, output))
    geometry, stage_pair, owner_banks = (Path(p).resolve() if p is not None else None
                                         for p in (geometry, stage_pair, owner_banks))
    common.need(owner_banks is None or stage_pair is not None, 'owner banks require stage-pair generation')
    generation = 11 if stage_pair is not None else 10
    root = Path(__file__).resolve().parents[2]
    inputs = (source, original_index, candidate) + tuple(p for p in (geometry, stage_pair, owner_banks) if p is not None)
    common.need(not output.exists() and not output.is_symlink() and output != root and root not in output.parents and
                all(output != p and p not in output.parents and output not in p.parents for p in inputs), 'fresh private output required')
    common.need(not any((p / 'HULK.EXE').exists() or (p / 'Hulk.exe').exists() for p in output.parents), 'not a game directory')
    plain(source, True); plain(candidate, True); plain(original_index)
    common.need(common.digest(original_index) == ORIGINAL_INDEX_SHA, 'wrong original PC index')
    original = common.index(original_index.read_bytes())
    pins = dict(PINS)
    files = {n: source / n for n in pins}
    if stage_pair is not None:
        plain(stage_pair, True)
        common.need(set(STAGE_PAIR_PINS) <= set(pins), 'base pin table incomplete')
        pins.update(STAGE_PAIR_PINS)
        files.update({n: stage_pair / n for n in STAGE_PAIR_PINS})
    for name, path in files.items():
        plain(path); common.need(common.digest(path) == pins[name], 'generation SHA mismatch: ' + name)
    replacement = common.index(files['index.ind'].read_bytes())
    changed = check_delta(original, replacement)
    expected_models, expected_quick = (2279, 2400) if generation == 11 else (2221, 2381)
    common.need(len(replacement['Models']) == expected_models and len(replacement['QuickDatas']) == expected_quick and
                len(replacement['Textures']) == 7305 and len(replacement['Datasets']) == 995, 'generation census')
    if generation == 11:
        common.need(len(replacement['Havoks']) == 1746, 'stage-pair Havok census')
    for name, group in common.GROUPS.items(): common.validate_arc(files[name], replacement[group])
    modules = candidate_files(candidate)
    if geometry is not None:
        plain(geometry, True)
        for name, pin in GEOMETRY.items():
            plain(geometry / name); common.need(common.digest(geometry / name) == pin, 'geometry SHA mismatch: ' + name)
    if owner_banks is not None:
        plain(owner_banks, True)
        for name, pin in STAGE_PAIR_OWNER_BANKS.items():
            plain(owner_banks / name); common.need(common.digest(owner_banks / name) == pin, 'owner bank SHA mismatch: ' + name)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.hulk-copyin-', dir=output.parent) as tmp:
        stage_root = Path(tmp) / 'candidate'; data = stage_root / 'Data'; data.mkdir(parents=True)
        inventory = {}
        def copy(src, relative, pin):
            dst = stage_root / relative; dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dst)
            common.need(common.digest(dst) == pin, 'copy SHA mismatch: ' + relative)
            inventory[relative] = pin
        for name, path in files.items(): copy(path, 'Data/' + name, pins[name])
        for row in modules:
            name = row['path']
            if name == 'HulkPC.ini':
                common.need(common.digest(candidate / name) == row['sha256'], 'INI changed')
                profile(candidate / name, stage_root / name, generation, owner_banks is not None)
                inventory[name] = common.digest(stage_root / name)
            else: copy(candidate / name, name, row['sha256'])
        if geometry is not None:
            for name, pin in GEOMETRY.items(): copy(geometry / name, 'HulkBridge/SM3/' + name, pin)
        if owner_banks is not None:
            for name, pin in STAGE_PAIR_OWNER_BANKS.items(): copy(owner_banks / name, 'HulkBridge/SM3/' + name, pin)
        for name, group in common.GROUPS.items(): common.validate_arc(data / name, replacement[group])
        report = dict(format='HulkPC-direct-copyin-candidate-v1', original_exe_sha256=EXE_SHA,
                      original_index_sha256=ORIGINAL_INDEX_SHA, changed_groups=changed,
                      files=inventory, geometry_included=geometry is not None,
                      direct_data_generation=generation, owner_capture_requested=owner_banks is not None,
                      geometry_draw_enabled=False, source_breakable_direct_closure=181 if generation == 11 else 162,
                      source_breakable_total=818, offline_validated=True, runtime_verified=False,
                      installation_approved=False)
        (stage_root / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
        common.need(not output.exists(), 'output already exists')
        stage_root.rename(output)
    return report


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for n in ('source', 'original-index', 'candidate', 'output'): p.add_argument('--' + n, type=Path, required=True)
    p.add_argument('--geometry', type=Path)
    p.add_argument('--stage-pair', type=Path, help='Exact private 181-record resource overlay; other archives remain Category 10')
    p.add_argument('--owner-banks', type=Path, help='Exact WIR2/OWN4 pair; request observation-only capture, not replacement')
    print(json.dumps(stage(**vars(p.parse_args())), indent=2))
