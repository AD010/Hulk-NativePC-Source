#!/usr/bin/env python3
"""Verify private initial-data export before it is used to reconstruct startup.

This validates a data-only candidate; it does not execute PPC or certify that
native TLS, relocations, imports or initialization routines are implemented.
"""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

PINNED_SHA = '346A73690303F6633BFDAF9850E78793FE07CDBFB8F849B89FBEE320630B11F0'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def uint(value, label, limit=0xffffffff):
    require(type(value) is int and 0 <= value <= limit, label)
    return value


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, 'Duplicate manifest field')
        result[key] = value
    return result


def verify(directory):
    root = Path(directory).resolve(strict=True)
    manifest = root / 'initial-data.json'
    require(manifest.is_file() and not manifest.is_symlink() and
            manifest.stat().st_size <= 16 * 1024 * 1024, 'Invalid manifest file')
    doc = json.loads(manifest.read_text(encoding='utf-8'), object_pairs_hook=unique_object)
    require(isinstance(doc, dict) and doc.get('schema') == 'HulkInitialDataCandidate1' and
            doc.get('source_sha256') == PINNED_SHA and doc.get('native_loader_ready') is False,
            'Unexpected export identity')
    base = uint(doc['image_base'], 'Invalid image base')
    size = uint(doc['image_size'], 'Invalid image size')
    end = base + size
    require(base and size and end <= 1 << 32, 'Invalid original image extent')
    sections = doc['sections']
    require(isinstance(sections, list) and 0 < len(sections) <= 96, 'Invalid section count')
    ranges = []
    for ordinal, section in enumerate(sections):
        start = uint(section['address'], 'Invalid section address')
        length = uint(section['size'], 'Invalid section size')
        require(length and base <= start and start + length <= end, 'Section outside image')
        require(type(section['executable']) is bool and type(section['writable']) is bool,
                'Invalid section flags')
        require(isinstance(section['cleared_import_slots'], list), 'Invalid slot list')
        ranges.append((start, start + length, ordinal))
    ranges.sort()
    require(all(a[1] <= b[0] for a, b in zip(ranges, ranges[1:])), 'Overlapping sections')

    def owner(address, width):
        matches = [ordinal for lo, hi, ordinal in ranges if lo <= address and address + width <= hi]
        require(len(matches) == 1, 'Address not owned by exactly one section')
        return matches[0]

    entry = uint(doc['entry_point'], 'Invalid entry point')
    require(sections[owner(entry, 4)]['executable'], 'Entry point is not executable')
    imports = doc['imports']
    require(isinstance(imports, list) and len(imports) <= 100000, 'Invalid import inventory')
    slots = [set() for _ in sections]
    all_slots = []
    for item in imports:
        require(isinstance(item['library'], str) and item['library'], 'Invalid import library')
        uint(item['ordinal'], 'Invalid import ordinal')
        value = uint(item['value_address'], 'Invalid import data slot')
        thunk = uint(item['thunk_address'], 'Invalid import thunk')
        require(value or thunk, 'Empty import record')
        if value:
            index = owner(value, 4)
            require(value not in slots[index], 'Duplicate import data slot')
            slots[index].add(value)
            all_slots.append(value)
        if thunk:
            require(base <= thunk and thunk + 16 <= end, 'Import thunk outside image')
    all_slots.sort()
    require(all(a + 4 <= b for a, b in zip(all_slots, all_slots[1:])), 'Overlapping import slots')
    payloads = []
    expected = {'initial-data.json'}
    for ordinal, section in enumerate(sections):
        start, length = section['address'], section['size']
        listed = [uint(x, 'Invalid cleared slot') for x in section['cleared_import_slots']]
        require(len(set(listed)) == len(listed), 'Duplicate cleared slot')
        if section['executable']:
            require(section['payload'] is None and not listed, 'Executable payload prohibited')
            continue
        name = f'data-{ordinal:03}.bin'
        require(section['payload'] == name and set(listed) == slots[ordinal],
                'Payload name or import clearing mismatch')
        expected.add(name)
        path = root / name
        require(path.is_file() and not path.is_symlink() and path.stat().st_size == length,
                'Missing or wrong-size section payload')
        digest = hashlib.sha256()
        with path.open('rb') as stream:
            for address in listed:
                stream.seek(address - start)
                require(stream.read(4) == bytes(4), 'Stale imported pointer in data payload')
            stream.seek(0)
            total = 0
            for block in iter(lambda: stream.read(1024 * 1024), b''):
                digest.update(block)
                total += len(block)
            require(total == length, 'Section changed during verification')
        payloads.append({'section': ordinal, 'size': length, 'sha256': digest.hexdigest()})
    require({p.name for p in root.iterdir()} == expected, 'Unexpected export files')
    require(payloads, 'No nonexecutable data exported')
    return payloads


class ExportVerificationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.doc = {'schema': 'HulkInitialDataCandidate1', 'source_sha256': PINNED_SHA,
                    'native_loader_ready': False, 'image_base': 0x82000000, 'image_size': 0x2000,
                    'entry_point': 0x82000000, 'sections': [
                        {'address': 0x82000000, 'size': 0x1000, 'executable': True,
                         'writable': False, 'payload': None, 'cleared_import_slots': []},
                        {'address': 0x82001000, 'size': 16, 'executable': False,
                         'writable': True, 'payload': 'data-001.bin',
                         'cleared_import_slots': [0x82001004]}],
                    'imports': [{'library': 'xboxkrnl.exe', 'ordinal': 1,
                                 'value_address': 0x82001004, 'thunk_address': 0x82000020}]}
        (self.root / 'data-001.bin').write_bytes(b'abcd' + bytes(4) + b'efghijkl')
        self.save()

    def save(self):
        (self.root / 'initial-data.json').write_text(json.dumps(self.doc), encoding='utf-8')

    def test_valid(self):
        self.assertEqual(verify(self.root)[0]['size'], 16)

    def test_stale_import_pointer(self):
        (self.root / 'data-001.bin').write_bytes(b'x' * 16)
        with self.assertRaises(ValueError):
            verify(self.root)

    def test_unlisted_import(self):
        self.doc['sections'][1]['cleared_import_slots'] = []
        self.save()
        with self.assertRaises(ValueError):
            verify(self.root)

    def test_executable_payload(self):
        self.doc['sections'][0]['payload'] = 'code.bin'
        self.save()
        with self.assertRaises(ValueError):
            verify(self.root)

    def test_overlap(self):
        self.doc['sections'][0]['size'] += 4
        self.save()
        with self.assertRaises(ValueError):
            verify(self.root)

    def test_truncated(self):
        (self.root / 'data-001.bin').write_bytes(bytes(15))
        with self.assertRaises(ValueError):
            verify(self.root)

    def test_unexpected_file(self):
        (self.root / 'default.xex').touch()
        with self.assertRaises(ValueError):
            verify(self.root)

    def test_duplicate_field(self):
        (self.root / 'initial-data.json').write_text('{"schema":1,"schema":2}')
        with self.assertRaises(ValueError):
            verify(self.root)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: validate_hulk_initial_data.py EXPORT_DIRECTORY | --self-test')
    if sys.argv[1] == '--self-test':
        unittest.main(argv=[sys.argv[0]])
    else:
        result = verify(sys.argv[1])
        print(f'Private initial data: {len(result)} nonexecutable sections verified; native loader not certified')
