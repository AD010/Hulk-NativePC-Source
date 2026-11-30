#!/usr/bin/env python3
"""Private, resumable HLSL export of the existing Hulk Xenos source bank."""
import argparse
import hashlib
import json
import re
import subprocess
import tempfile
import zipfile
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor

SHA = re.compile(r'[0-9a-f]{64}')
ARCHIVE = 'c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd'


def digest(data):
    return hashlib.sha256(data).hexdigest()


def entries(bank):
    manifest = json.loads(bank.read('manifest.json'))
    rows = manifest['shader_containers']
    if manifest['archive_sha256'] != ARCHIVE or len(rows) != 5194:
        raise ValueError('wrong original Hulk source bank')
    seen = set()
    for row in rows:
        key = row['sha256']
        if not SHA.fullmatch(key) or key in seen or row['stage'] not in ('PS','VS'):
            raise ValueError('invalid source identity')
        seen.add(key)
        info = bank.getinfo('Xenos/'+key+'.xenos.bin')
        if not 36 <= info.file_size <= 8<<20 or info.file_size != row['bytes']:
            raise ValueError('source extent differs')
        code = bank.read(info)
        if digest(code) != key:
            raise ValueError('source SHA differs')
        yield key, row['stage'], code


def export_one(row, out, tool, common, identity):
    key, stage, code = row
    target = out/(key+'.hlsl'); stamp = out/(key+'.json')
    if target.is_file() and stamp.is_file():
        try:
            old = json.loads(stamp.read_text(encoding='utf-8'))
            if old == dict(identity, source=key, stage=stage, hlsl=digest(target.read_bytes())):
                return key, 'cached'
        except (OSError, ValueError):
            pass
    try:
        with tempfile.TemporaryDirectory(dir=out, prefix='.export-') as work:
            work = Path(work)
            source, result = work/'shader.bin', work/'shader.hlsl'
            source.write_bytes(code)
            proc = subprocess.run([str(tool),'--hulk-hlsl',str(source),str(result),str(common)],
                                  capture_output=True, timeout=60)
            if proc.returncode or not result.is_file():
                return key, 'translator_failed'
            if not 1 <= result.stat().st_size <= 16<<20:
                return key, 'invalid_hlsl'
            raw = result.read_bytes()
            if b'void main(' not in raw:
                return key, 'invalid_hlsl'
            meta = work/'stamp.json'
            meta.write_text(json.dumps(dict(identity, source=key, stage=stage, hlsl=digest(raw))),encoding='utf-8')
            result.replace(target); meta.replace(stamp)
            return key, 'exported'
    except subprocess.TimeoutExpired:
        return key, 'timeout'
    except OSError:
        return key, 'io_error'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('bank','xenosrecomp','common','out'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--workers',type=int,default=4)
    p.add_argument('--limit',type=int,default=0)
    a = p.parse_args()
    out=a.out.resolve();repo=Path(__file__).resolve().parents[3]
    if out==repo or repo in out.parents or a.workers not in range(1,9) or a.limit<0:
        p.error('private output outside repository; workers 1..8; nonnegative limit')
    tool,common=a.xenosrecomp.resolve(),a.common.resolve()
    identity={'tool':digest(tool.read_bytes()),'common':digest(common.read_bytes())}
    with zipfile.ZipFile(a.bank) as bank:
        rows=list(entries(bank)) # validate all source bytes first
    out.mkdir(parents=True,exist_ok=True)
    with ThreadPoolExecutor(max_workers=a.workers) as pool:
        results=list(pool.map(lambda row:export_one(row,out,tool,common,identity),rows[:a.limit or None]))
    report={'verified_source_count':len(rows),'attempted':len(results),'results':dict(results),
            'hlsl_ready':sum(status in ('cached','exported') for _,status in results),
            'compiled_d3d9':0,'runtime_verified':False}
    (out/'export_report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(report['hlsl_ready'],'HLSL files ready of',len(results),'attempted')
    return 0 if report['hlsl_ready']==len(results) else 1

if __name__=='__main__':raise SystemExit(main())
