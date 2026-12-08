"""Audit every Xbox DATASETS allocation using the actual decoded IND metadata."""
import argparse
import collections
import hashlib
import json
import mmap
import zlib
from pathlib import Path
from xbox_dataset_slots import decode_slot, MAX_TAIL


def audit(archive, catalog):
    source = catalog['platforms']['XBOX360']
    index = {g['name'].lower(): {r['hash']: (r['offset'], r['size'], r['unknown'])
             for r in g['entries']} for g in source['archives']}
    rows = sorted(index['datasets'].items(), key=lambda item: item[1][0])
    counts = collections.Counter()
    variants = collections.defaultdict(dict)
    details, errors = [], []
    with open(archive, 'rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
        digest = hashlib.sha256(data).hexdigest()
        for i, (key, (offset, size, _)) in enumerate(rows):
            boundary = rows[i+1][1][0] if i+1 < len(rows) else len(data)
            end = offset+size
            try:
                if not 4 <= offset < end <= boundary <= len(data):
                    raise ValueError('indexed slot extent')
                name, groups, issues = decode_slot(data[offset:end],
                    data[end:min(boundary,end+MAX_TAIL)], index, key)
            except (ValueError, zlib.error) as exc:
                errors.append({'hash':f'{key:08X}','error':str(exc)})
                continue
            for group, records in groups.items():
                counts[group] += len(records)
                for rid, payload in records.items():
                    versions = variants[(group,rid)]
                    checksum = hashlib.sha256(payload).hexdigest()
                    versions.setdefault(checksum, []).append(f'{key:08X}')
            details.append({'hash':f'{key:08X}','name':name.decode('ascii'),
                            'groups':{g:len(r) for g,r in groups.items()},**issues})
    return {'archive_sha256':digest,'index_sha256':source['sha256'],
            'valid':len(details),'errors':errors,'embedded':dict(sorted(counts.items())),
            'conflicts':[{'group':g,'hash':f'{rid:08X}','versions':v}
                         for (g,rid),v in sorted(variants.items()) if len(v)>1],
            'datasets':details}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive',type=Path)
    parser.add_argument('index_catalog',type=Path)
    parser.add_argument('report',type=Path)
    args = parser.parse_args()
    report = audit(args.archive, json.loads(args.index_catalog.read_text(encoding='utf-8')))
    args.report.write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print('Datasets:',report['valid'],'errors:',len(report['errors']),
          'embedded:',sum(report['embedded'].values()))
    return int(bool(report['errors']))


if __name__ == '__main__':
    raise SystemExit(main())
