"""Optional real original-PC ShaderEffects serialization regression."""
import hashlib
import os
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from build_hulk_pc_bridge import parse_index, SHA256_PC_INDEX
from pc_effect_layout import inspect_effect, serialize_candidate


@unittest.skipUnless(os.environ.get('HULK_PC_ORIGINAL_INDEX') and os.environ.get('HULK_PC_ORIGINAL_SHADEREF'),
                     'private original PC index and ShaderEffects archive required')
class OriginalEffectLayout(unittest.TestCase):
    def test_original_effect_roundtrip(self):
        index = Path(os.environ['HULK_PC_ORIGINAL_INDEX']).read_bytes()
        arc = Path(os.environ['HULK_PC_ORIGINAL_SHADEREF']).read_bytes()
        self.assertEqual(hashlib.sha256(index).hexdigest(), SHA256_PC_INDEX)
        self.assertEqual(hashlib.sha256(arc).hexdigest(),
                         '6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396')
        rows = dict(parse_index(index))['ShaderEffects']
        totals = {'VS':0, 'PS':0}
        techniques = rejected = 0
        for offset, size, reserved in rows.values():
            self.assertFalse(reserved)
            payload = arc[offset:offset+size]
            layout = inspect_effect(payload)
            self.assertEqual(serialize_candidate(payload), payload)
            techniques += len(layout['techniques'])
            programs = layout['programs']
            for p in programs:
                totals[p['stage']] += 1
            if not programs:
                continue
            p = programs[0]
            bad = bytearray(payload)
            bad[p['length_offset']] ^= 1
            replacements = {(p['stage'],p['ordinal']):payload[p['start']:p['end']] for p in programs}
            for call in (lambda: inspect_effect(bytes(bad)),
                         lambda: serialize_candidate(payload, {(p['stage'],p['ordinal']):payload[p['start']:p['end']]}),
                         lambda: serialize_candidate(payload, replacements)):
                with self.assertRaises(ValueError):
                    call()
                rejected += 1
        self.assertEqual((len(rows), techniques, totals, rejected), (36, 98, {'VS':98,'PS':98}, 105))


if __name__ == '__main__':
    unittest.main()
