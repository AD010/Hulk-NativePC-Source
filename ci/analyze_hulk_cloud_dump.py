#!/usr/bin/env python3
"""Private, bounded metadata analysis of Hulk QA ZIP/directory and minidumps."""
import argparse
import collections
import json
from pathlib import Path, PurePosixPath
import re
import struct
import zipfile

MAX_TEXT = 32 * 1024 * 1024
MAX_LINE = 8 * 1024 * 1024
REJECT = re.compile(r'frame=(\d+) not presented: (.*)')
FRONTEND = re.compile(r'\[HULK/QA-FRONTEND(?:-OWNER)?\] (?:mode|state)=(title|confirm|entered|left)\b')
MISSING_INTRO = re.compile(r'\[NtCreateFile\] FAILED:.*[\\/](SEGA|EOR|MARVEL|CRI)\.USM.*\b0xc000000f\b', re.I)

VM_FRONTEND_REQUEST = re.compile(
    r'\[HULK/EOR-VM-STATE-R\] calls=(\d+) original_native=0x8264C798\b.*?'
    r'vm_state_before=(0x[0-9A-Fa-f]{8}) vm_state_requested=(0x[0-9A-Fa-f]{8}) '
    r'complete_ppc_source_chain=(true|false); owner_page=UIWidget_FrontendMenu '
    r'owner_object=(0x[0-9A-Fa-f]{8}) owner_definition=(0x[0-9A-Fa-f]{8}) '
    r'owner_key=(0x[0-9A-Fa-f]{8});')


def frontend_request_summary(data):
    """Bounded pre-call observations; a request does not prove a transition."""
    first = []
    last = collections.deque(maxlen=16)
    count = 0
    title_requests = 0
    for number, line in enumerate(data.splitlines(), 1):
        match = VM_FRONTEND_REQUEST.search(line)
        if not match:
            continue
        calls, before, requested, complete, owner, definition, key = match.groups()
        event = {'line': number, 'call': int(calls), 'before': before,
                 'requested': requested, 'complete_chain': complete == 'true',
                 'owner': owner, 'definition': definition, 'key': key}
        count += 1
        if event['complete_chain'] and int(requested, 16) == 0x1697A118:
            title_requests += 1
        if len(first) < 16:
            first.append(event)
        else:
            last.append(event)
    return {'count': count, 'complete_title_requests': title_requests,
            'omitted': count - len(first) - len(last), 'events': first + list(last)}


def log_summary(data):
    reasons = collections.Counter()
    first = {}
    event_count = 0
    head = []
    tail = collections.deque(maxlen=32)

    def record(event):
        nonlocal event_count
        event_count += 1
        if len(head) < 32:
            head.append(event)
        else:
            tail.append(event)

    for number, line in enumerate(data.splitlines(), 1):
        match = REJECT.search(line)
        if match:
            frame, reason = match.groups()
            reason = reason[:512]
            reasons[reason] += 1
            first.setdefault(reason, int(frame))
            record({'line': number, 'kind': 'frame_rejected', 'frame': int(frame)})
        match = FRONTEND.search(line)
        if match:
            record({'line': number, 'kind': 'frontend', 'state': match[1]})
        match = MISSING_INTRO.search(line)
        if match:
            record({'line': number, 'kind': 'intro_file_missing', 'movie': match[1].upper()})
    return {'rejections': dict(reasons), 'first_frame': first,
            'startup_event_count': event_count, 'startup_events_omitted': event_count - len(head) - len(tail),
            'startup_events': head + list(tail),
            'frontend_state_requests': frontend_request_summary(data)}


def gfx_info(data):
    result = {}
    for label, key in [('Total frames', 'frames'), ('Total graphics pipelines', 'graphics_pipelines'),
                       ('Total compute pipelines', 'compute_pipelines'), ('Total allocations', 'allocations')]:
        found = re.search(r'^\s*' + label + r':\s*(\d+)\s*$', data, re.M)
        if found:
            result[key] = int(found[1])
    return result


def gfx_calls(data):
    counts = collections.Counter()
    errors = []
    malformed = 0
    for line in data.splitlines():
        if not line.strip():
            continue
        if len(line) > MAX_LINE:
            malformed += 1
            continue
        try:
            row = json.loads(line)
            if not isinstance(row, dict):
                raise ValueError('not an object')
        except (ValueError, RecursionError):
            malformed += 1
            continue
        call = row.get('function')
        if not isinstance(call, dict):
            continue
        name = call.get('name')
        if not isinstance(name, str) or not re.fullmatch(r'vk[A-Za-z0-9_]{1,100}', name):
            malformed += 1
            continue
        counts[name] += 1
        value = call.get('return')
        if isinstance(value, str) and value.startswith('VK_ERROR_') and len(errors) < 64:
            errors.append({'index': row.get('index'), 'function': name, 'result': value[:128]})
    return {'calls': dict(counts), 'draws': sum(n for k, n in counts.items() if k.startswith('vkCmdDraw')),
            'presents': counts['vkQueuePresentKHR'], 'errors': errors, 'malformed_lines': malformed}


def minidump(path):
    """Read directory/exception/module metadata, never dump memory or context bytes."""
    with Path(path).open('rb') as f:
        size = f.seek(0, 2)
        def read(offset, count):
            if offset < 0 or count < 0 or count > MAX_TEXT or offset + count > size:
                raise ValueError('out-of-range minidump record')
            f.seek(offset)
            data = f.read(count)
            if len(data) != count:
                raise ValueError('truncated minidump record')
            return data
        magic, version, count, directory = struct.unpack('<4sIII', read(0, 16))
        if magic != b'MDMP' or version & 0xffff != 0xa793 or count > 4096:
            raise ValueError('invalid minidump header')
        streams = {}
        for kind, length, rva in struct.iter_unpack('<III', read(directory, count * 12)):
            if rva + length > size:
                raise ValueError('invalid minidump stream bounds')
            if kind in (4, 6):
                if kind in streams:
                    raise ValueError('duplicate minidump stream')
                streams[kind] = (length, rva)
        if 6 not in streams:
            return {'state': 'no_exception_stream'}
        length, rva = streams[6]
        if length < 168:
            raise ValueError('truncated exception stream')
        thread, _, code, flags, _, address, params = struct.unpack_from('<IIIIQQI', read(rva, 40))
        if params > 15:
            raise ValueError('invalid exception parameter count')
        result = {'state': 'exception_metadata', 'thread': thread, 'code': f'0x{code:08x}',
                  'flags': flags, 'address': f'0x{address:x}'}
        if 4 in streams:
            length, rva = streams[4]
            if length < 4:
                raise ValueError('invalid module stream')
            modules, = struct.unpack('<I', read(rva, 4))
            if modules > 4096 or 4 + 108 * modules > length:
                raise ValueError('invalid module count')
            matches = []
            for offset in range(rva + 4, rva + 4 + 108 * modules, 108):
                base, image_size, _, _, name_rva = struct.unpack('<QIIII', read(offset, 24))
                if base <= address < base + image_size:
                    n, = struct.unpack('<I', read(name_rva, 4))
                    if n > 32768 or n % 2:
                        raise ValueError('invalid module name')
                    name = read(name_rva + 4, n).decode('utf-16-le', errors='replace')
                    matches.append({'module': name.replace('\\', '/').split('/')[-1],
                                    'module_offset': f'0x{address-base:x}'})
            if len(matches) == 1:
                result.update(matches[0])
        return result


def analyze(source):
    result = {'status': None, 'input_status': None, 'logs': {}, 'gfx_info': {}, 'gfx_calls': {}, 'rejected_frames': {},
              'crash_metadata': {}, 'skipped': []}
    def consume(name, length, read):
        leaf = PurePosixPath(name).name
        kind = ('status' if name == 'status.json' else 'input_status' if name == 'input-status.json' else 'logs' if re.fullmatch(r'incredible_hulk.*\.log', leaf)
                else 'gfx_info' if leaf == 'info.stdout.txt' else 'gfx_calls' if leaf == 'capture.jsonl'
                else 'rejected_frames' if re.fullmatch(r'eor-rejected-\d+\.json', leaf)
                else 'crash_metadata' if leaf == 'crash-metadata.json' else None)
        if kind is None:
            return
        if length > MAX_TEXT:
            result['skipped'].append({'file': name, 'reason': 'size_limit'})
            return
        try:
            data = read().decode('utf-8-sig', errors='replace')
            if kind in ('status', 'input_status'):
                doc = json.loads(data)
                if not isinstance(doc, dict):
                    raise ValueError('not an object')
                result[kind] = doc
            elif kind == 'logs':
                result[kind][name] = log_summary(data)
            elif kind == 'gfx_info':
                result[kind][name] = gfx_info(data)
            elif kind == 'gfx_calls':
                result[kind][name] = gfx_calls(data)
            else:
                doc = json.loads(data)
                if not isinstance(doc, dict):
                    raise ValueError('not an object')
                result[kind][name] = doc
        except (ValueError, OSError, RecursionError, zipfile.BadZipFile) as error:
            result['skipped'].append({'file': name, 'reason': type(error).__name__})
    source = Path(source)
    if source.is_dir():
        for path in sorted(source.rglob('*')):
            if path.is_file() and not path.is_symlink() and path.resolve().is_relative_to(source.resolve()):
                consume(path.relative_to(source).as_posix(), path.stat().st_size, path.read_bytes)
    else:
        with zipfile.ZipFile(source) as z:
            for item in z.infolist():
                if not item.is_dir():
                    consume(item.filename.replace('\\', '/'), item.file_size, lambda: z.read(item))
    return result


def compact(report):
    """Small private source-matched report readable without binary ZIP access."""
    result = {'status': report['status'], 'input_status': report.get('input_status'), 'logs': report['logs'],
              'rejected_frames': {}, 'crash_metadata': report['crash_metadata']}
    for name, frame in sorted(report['rejected_frames'].items()):
        failure = frame.get('failure') or {}
        commands = frame.get('commands') or []
        record = {k: v for k, v in frame.items() if k != 'commands'}
        candidates = [c for c in commands if c.get('draw') is not None]
        focus = [c for c in commands if
                 (failure.get('draw') is not None and c.get('draw') == failure['draw']) or
                 (failure.get('command') is not None and c.get('index') == failure['command'])]
        # Preserve the failed command with metadata, plus a small original
        # draw sample even when failure happened in material preparation.
        record['focus'] = focus[:2] or candidates[:1]
        # Loading frames may contain no Draw, Clear or Resolve. Preserve
        # their actual bounded chronology instead of an empty Draw focus.
        # Completeness is metadata only, never permission to replay.
        if frame.get('draw_count') == 0:
            timeline = commands if len(commands) <= 64 else commands[:32] + commands[-32:]
            record['loading_timeline'] = timeline
            record['loading_timeline_complete'] = (
                frame.get('omitted_commands') == 0 and
                frame.get('command_count') == len(timeline) == len(commands) and
                all(c.get('index') == i for i, c in enumerate(timeline)))
        # Preserve producer identity and exact copy rectangles even when
        # the failed Draw is far from the original shadow pass. Keep the
        # full fixed-state snapshots in the private ZIP, not this index.
        record['resolve_dependencies'] = [
            {k: c[k] for k in ('index', 'kind', 'gpr', 'source_rect',
                               'destination_point', 'resolve_owner', 'clear')
             if k in c} | {
                'targets': {k: targets[k] for k in
                            ('rt0', 'depth', 'color_extent', 'depth_extent')
                            if k in targets}
             }
            for c in commands if c.get('kind') in (5, 6)
            for targets in [c.get('resolve_targets') or c.get('targets') or {}]
        ]
        record['total_sampled_commands'] = len(commands)
        result['rejected_frames'][name] = record
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--minidump', action='store_true')
    parser.add_argument('--compact', action='store_true')
    args = parser.parse_args()
    if args.source.resolve() == args.output.resolve():
        parser.error('output cannot overwrite input')
    try:
        report = minidump(args.source) if args.minidump else analyze(args.source)
        if args.compact:
            if args.minidump:
                raise ValueError('compact report requires game QA input')
            report = compact(report)
            # Binary artifacts stay in the existing private release ZIP.
            # Avoid writing oversized connector metadata, preserve full ZIP.
            if len(json.dumps(report, ensure_ascii=True)) > 700_000:
                raise ValueError('compact private QA report exceeds limit')
        args.output.write_text(json.dumps(report, indent=2, ensure_ascii=True), encoding='utf-8')
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, f'Private diagnostic read failed: {type(error).__name__}\n')


if __name__ == '__main__':
    main()
