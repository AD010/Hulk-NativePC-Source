import struct
import sys
import unittest
from copy import deepcopy
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from stage_category10_havok_alias_resources import (
    validate_index_transition,
    validate_append_only_archive,
)


class IndexTransitionTests(unittest.TestCase):
    def setUp(self):
        self.base = {
            'Models': {1: (4, 4, 0)},
            'Havoks': {0x10: (4, 4, 0), 0x20: (8, 4, 0)},
            'QuickDatas': {0x100: (4, 16, 0), 0x200: (20, 8, 0)},
            'Datasets': {0x300: (4, 4, 0)},
        }
        self.target = deepcopy(self.base)
        self.target['Havoks'][0x30] = (12, 4, 0)
        self.target['QuickDatas'][0x100] = (28, 16, 0)
        self.report = {
            'aliases': {'00000010': '00000030'},
            'records': {'00000100': [[184, '00000010', '00000030']]},
        }

    def test_valid_scoped_delta(self):
        added, changed = validate_index_transition(
            self.base, self.target, self.report, {0x100}, expected_alias_count=1, expected_lane_count=1)
        self.assertEqual(added, {0x30})
        self.assertEqual(changed, {0x100})

    def test_rejects_unselected_group_mutation(self):
        bad = deepcopy(self.target)
        bad['Models'][1] = (4, 8, 0)
        with self.assertRaises(ValueError):
            validate_index_transition(self.base, bad, self.report, {0x100}, 1, 1)

    def test_rejects_removed_original_havok(self):
        bad = deepcopy(self.target)
        del bad['Havoks'][0x20]
        with self.assertRaises(ValueError):
            validate_index_transition(self.base, bad, self.report, {0x100}, 1, 1)

    def test_rejects_unreported_quickdata_change(self):
        bad = deepcopy(self.target)
        bad['QuickDatas'][0x200] = (44, 8, 0)
        with self.assertRaises(ValueError):
            validate_index_transition(self.base, bad, self.report, {0x100}, 1, 1)

    def test_rejects_dropped_quickdata_id(self):
        bad = deepcopy(self.target)
        del bad['QuickDatas'][0x200]
        with self.assertRaises(ValueError):
            validate_index_transition(self.base, bad, self.report, {0x100}, 1, 1)

    def test_rejects_alias_id_collision(self):
        bad_report = deepcopy(self.report)
        bad_report['aliases']['00000020'] = '00000030'
        with self.assertRaises(ValueError):
            validate_index_transition(self.base, self.target, bad_report, {0x100}, 2)

    def test_rejects_wrong_reference_target(self):
        bad_report = deepcopy(self.report)
        bad_report['records']['00000100'][0][2] = '00000020'
        with self.assertRaises(ValueError):
            validate_index_transition(self.base, self.target, bad_report, {0x100}, 1, 1)


class AppendOnlyArchiveTests(unittest.TestCase):
    def test_accepts_append_and_scoped_replacement(self):
        base = struct.pack('<I', 12) + b'ORIGINAL' + b'old-footer'
        target = struct.pack('<I', 16) + b'ORIGINAL' + b'NEW!' + b'new-footer'
        base_rows = {1: (4, 4, 0), 2: (8, 4, 0)}
        target_rows = {1: (4, 4, 0), 2: (12, 4, 0)}
        validate_append_only_archive(base, target, base_rows, target_rows,
                                     set(), {2}, 'fixture')

    def test_rejects_original_prefix_mutation(self):
        base = struct.pack('<I', 12) + b'ORIGINAL' + b'old-footer'
        target = struct.pack('<I', 16) + b'ORIGINA!' + b'NEW!' + b'new-footer'
        base_rows = {1: (4, 4, 0), 2: (8, 4, 0)}
        target_rows = {1: (4, 4, 0), 2: (12, 4, 0)}
        with self.assertRaises(ValueError):
            validate_append_only_archive(base, target, base_rows, target_rows,
                                         set(), {2}, 'fixture')

    def test_rejects_relocation_of_untouched_record(self):
        base = struct.pack('<I', 12) + b'ORIGINAL' + b'old-footer'
        target = struct.pack('<I', 16) + b'ORIGINAL' + b'NEW!' + b'new-footer'
        base_rows = {1: (4, 4, 0), 2: (8, 4, 0)}
        target_rows = {1: (4, 4, 0), 2: (12, 4, 0)}
        with self.assertRaises(ValueError):
            validate_append_only_archive(base, target, base_rows, target_rows,
                                         set(), set(), 'fixture')

    def test_rejects_nonappend_replacement(self):
        base = struct.pack('<I', 12) + b'ORIGINAL' + b'old-footer'
        target = struct.pack('<I', 16) + b'ORIGINAL' + b'NEW!' + b'new-footer'
        base_rows = {1: (4, 4, 0), 2: (8, 4, 0)}
        target_rows = {1: (4, 4, 0), 2: (11, 4, 0)}
        with self.assertRaises(ValueError):
            validate_append_only_archive(base, target, base_rows, target_rows,
                                         set(), {2}, 'fixture')

    def test_rejects_invented_archive_id(self):
        base = struct.pack('<I', 8) + b'BASE' + b'old-footer'
        target = struct.pack('<I', 12) + b'BASE' + b'NEW!' + b'new-footer'
        base_rows = {1: (4, 4, 0)}
        target_rows = {1: (4, 4, 0), 3: (8, 4, 0)}
        with self.assertRaises(ValueError):
            validate_append_only_archive(base, target, base_rows, target_rows,
                                         {2}, set(), 'fixture')


if __name__ == '__main__':
    unittest.main()
