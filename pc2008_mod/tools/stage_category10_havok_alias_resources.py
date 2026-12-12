#!/usr/bin/env python3
"""Stage a pinned Category 10 package with the scoped Havok alias overlay.

This creates a private sidecar candidate. It does not install the mod or claim
that the PC game has loaded or simulated the added Havok resources.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile

import stage_category7_resources as common
import stage_category10_resources as base10

PINS = {
    'index.ind': '95915d2b9fa3ab050ba57806b0b2811f3d3d30206f85e5ee63619854342c82e7',
    'HAVOKS.ARC': '8c91cc8f038f4fab2db5c0ff473a8fa458f378fa0a542ab880ea04a02391ba5c',
    'QUICKDAT.ARC': '3ab31b75976422a49831ce6c9374532ac73682b2ea2fc219d6bc865540023b72',
}
REPORT_SHA = '3646f4ffb68083b324ac0a340e19da2def1388d0241b541286cf1a93fc1368de'
QD_IDS = {0x241a8d20, 0x2a954150, 0x2b4f57fb, 0x3ec42b8f, 0x438a5d41, 0x587d3a1a,
          0x74786953, 0x8291748a, 0xaad36fac, 0xbdaaa63c, 0xe8266bf7, 0xf8c39094}


def sha(path):
    common.need(path.is_file() and not path.is_symlink(), f'missing/unsafe file: {path}')
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def validate_index_transition(base, target, report, expected_qd=None,
                              expected_alias_count=20, expected_lane_count=21):
    common.need(list(base) == list(target), 'index group order changed')
    aliases = {int(k, 16): int(v, 16) for k, v in report['aliases'].items()}
    rows = report['records']
    common.need(len(aliases) == expected_alias_count == len(set(aliases.values())), 'alias map size/uniqueness')
    qd = {int(k, 16) for k in rows}
    expected_qd = qd if expected_qd is None else expected_qd
    common.need(qd == expected_qd and set(base['QuickDatas']) == set(target['QuickDatas']), 'QuickData IDs/delta')
    common.need(set(base['Havoks']) <= set(target['Havoks']), 'original Havok ID removed')
    added = set(target['Havoks']) - set(base['Havoks'])
    common.need(added == set(aliases.values()), 'appended Havok IDs differ from aliases')
    for k, v in base['Havoks'].items(): common.need(target['Havoks'][k] == v, f'original Havok changed {k:08x}')
    changed = {k for k, v in base['QuickDatas'].items() if target['QuickDatas'][k] != v}
    common.need(changed == expected_qd, 'QuickData changes differ from report')
    for k, v in base['QuickDatas'].items():
        now = target['QuickDatas'][k]
        common.need((now[1] == v[1] and now[2] == 0) if k in changed else now == v,
                    f'QuickData row invalid {k:08x}')
    for group in base:
        if group not in ('Havoks', 'QuickDatas'):
            common.need(target[group] == base[group], f'unselected index group changed: {group}')
    lanes = 0
    for entries in rows.values():
        common.need(isinstance(entries, list) and entries, 'empty Stage reference list')
        for offset, old, new in entries:
            old, new = int(old, 16), int(new, 16)
            common.need(isinstance(offset, int) and offset >= 0 and aliases.get(old) == new and
                        old in base['Havoks'] and new in added, 'invalid typed Stage alias reference')
            lanes += 1
    common.need(lanes == expected_lane_count, 'typed Stage rewrite count')
    if expected_alias_count == 20:
        common.need(len(base['Havoks']) == 1726 and len(target['Havoks']) == 1746 and
                    len(base['QuickDatas']) == len(target['QuickDatas']) == 2381, 'Category 10 census')
    return added, changed


def validate_append_only_archive(base, target, base_rows, target_rows, added, replaced, label):
    common.need(len(base) >= 8 and len(target) >= 8, f'truncated {label}')
    end, next_end = int.from_bytes(base[:4], 'little'), int.from_bytes(target[:4], 'little')
    common.need(4 <= end < len(base)-3 and next_end > end and target[4:end] == base[4:end],
                f'{label} changed original prefix or failed to append')
    common.need(set(base_rows) <= set(target_rows) and set(target_rows)-set(base_rows) == added,
                f'{label} resource ID delta')
    for k, v in base_rows.items():
        row = target_rows[k]
        common.need((row[0] >= end and row[1] == v[1] and row[2] == 0) if k in replaced else row == v,
                    f'{label} invalid row {k:08x}')
    for k in added:
        off, size, reserved = target_rows[k]
        common.need(off >= end and size > 0 and reserved == 0, f'{label} invalid appended row {k:08x}')


def verify_overlay(base_root, overlay):
    data = base_root/'HulkBridge'/'Data'
    report_path = overlay/'report.json'
    common.need(sha(report_path) == REPORT_SHA, 'alias report SHA mismatch')
    report = json.loads(report_path.read_text(encoding='utf-8'))
    common.need(report.get('format') == 'HulkPC-category10-scoped-havok-alias-candidate-v1' and
                report.get('base_index_sha256') == base10.PINS['index.ind'], 'wrong alias report')
    census = {'source_records':818,'direct_closed_records':162,'exact_source_records_before':75,
              'source_only_quickdata_records':43,'modified_quickdata_records':12,
              'new_havok_aliases':20,'rigid_bodies_in_aliases':137,
              'typed_stage_reference_rewrites':21,'embedded_changed_quickdata':0,
              'embedded_original_shared_havoks_preserved':29}
    common.need(all(report.get(k) == v for k,v in census.items()), 'alias evidence census mismatch')
    common.need(set(report.get('files', {})) == set(PINS), 'overlay inventory mismatch')
    for name, pin in PINS.items():
        common.need(sha(overlay/name) == pin and report['files'][name] ==
                    {'bytes':(overlay/name).stat().st_size,'sha256':pin}, f'overlay identity mismatch: {name}')
    before = common.index((data/'index.ind').read_bytes())
    after = common.index((overlay/'index.ind').read_bytes())
    added, changed = validate_index_transition(before, after, report, QD_IDS, 20, 21)
    validate_append_only_archive((data/'HAVOKS.ARC').read_bytes(), (overlay/'HAVOKS.ARC').read_bytes(),
                                 before['Havoks'], after['Havoks'], added, set(), 'HAVOKS.ARC')
    validate_append_only_archive((data/'QUICKDAT.ARC').read_bytes(), (overlay/'QUICKDAT.ARC').read_bytes(),
                                 before['QuickDatas'], after['QuickDatas'], set(), changed, 'QUICKDAT.ARC')
    common.validate_arc(overlay/'HAVOKS.ARC', after['Havoks'])
    common.validate_arc(overlay/'QUICKDAT.ARC', after['QuickDatas'])
    return after, added, changed


def stage(source, overlay, output):
    source, overlay, output = (Path(p).resolve() for p in (source, overlay, output))
    common.need(source.is_dir() and overlay.is_dir() and not output.exists(), 'source/overlay or fresh output invalid')
    common.need(output not in source.parents and source not in output.parents and
                output not in overlay.parents and overlay not in output.parents and output != source and output != overlay,
                'output must be separate from source and overlay')
    common.need(not (output.parent/'HULK.EXE').exists() and not (output.parent/'Hulk.exe').exists(),
                'refusing to stage beside game executable')
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.hulk-cat10-alias-', dir=output.parent) as temp:
        base = Path(temp)/'base'
        base10.stage(source, base)
        groups, added, changed = verify_overlay(base, overlay)
        candidate = Path(temp)/'candidate'
        shutil.copytree(base, candidate)
        final = candidate/'HulkBridge'/'Data'
        for name, pin in PINS.items():
            shutil.copyfile(overlay/name, final/name)
            common.need(sha(final/name) == pin, f'final copy SHA mismatch: {name}')
        for name, group in common.GROUPS.items(): common.validate_arc(final/name, groups[group])
        pins = dict(base10.PINS); pins.update(PINS)
        result = {'format':'HulkPC-category10-havok-alias-private-staging-v1','archive_sha256':pins,
                  'record_counts':{k:len(v) for k,v in groups.items()},
                  'archive_bytes':sum((final/n).stat().st_size for n in pins),
                  'new_havok_aliases':len(added),'modified_quickdata_records':len(changed),
                  'typed_stage_reference_rewrites':21,'source_direct_dependency_closure':162,
                  'source_breakable_total':818,'offline_validated':True,'asi_included':False,
                  'runtime_verified':False,'installation_approved':False}
        (candidate/'report.json').write_text(json.dumps(result, indent=2)+'
', encoding='utf-8')
        candidate.rename(output)
    return result


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source', type=Path, required=True, help='13 source Category 10 archives')
    p.add_argument('--alias-overlay', type=Path, required=True, help='pinned three-file overlay plus report.json')
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    print(json.dumps(stage(a.source, a.alias_overlay, a.output), indent=2))
