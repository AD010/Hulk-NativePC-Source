import struct
import sys
import unittest
import zlib
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from audit_shader_source_crosswalk import audit, parse_arc_footer, parse_index, scan_xenos_ps_containers


def words(order, *values):
    return struct.pack(order + f"{len(values)}I", *values)


def d3d9_shader(version):
    return words("<", version, 0x0008FFFE, 0x42415443, 28, 0xFFFF,
                 version, 0, 28, 0, 0, 0x05000051, 0xA00F0000,
                 0xFFFF, 0, 0, 0, 0xFFFF)


def xenos_ps_container():
    ctab = words(">", 28, 0, 0, 0, 28, 0, 0)
    return words(">", 0x102A1100, 68, 4, 0, 36, 0, 64, 0, 0) + words(">", 28) + ctab + bytes(4)


def make_index(byte_order, shader_entries):
    groups = [("ShaderEffects", shader_entries)]
    groups.extend((f"Unused{i:02d}", {}) for i in range(25))
    count = 52
    out = bytearray(4 + 4 * (count + 1))
    offsets = []
    for name, entries in groups:
        offsets.append(len(out))
        raw = name.encode("ascii") + b"\0"
        out.extend(raw)
        out.extend(b"\0" * (-len(raw) % 4))
        offsets.append(len(out))
        keys = sorted(entries)
        out.extend(struct.pack(byte_order + "I", len(keys)))
        for key in keys:
            out.extend(struct.pack(byte_order + "I", key))
        for key in keys:
            out.extend(struct.pack(byte_order + "III", *entries[key]))
    offsets.append(len(out))
    out.extend(struct.pack(byte_order + "I", 1000))
    struct.pack_into(byte_order + "I", out, 0, count)
    struct.pack_into(byte_order + f"{count + 1}I", out, 4, *offsets)
    return bytes(out)


def make_arc(byte_order, stamp_bytes, payloads):
    ordered = sorted(payloads, key=lambda row: row[0])
    body = bytearray(b"\0\0\0\0")
    entries = {}
    for key, name, payload in ordered:
        offset = len(body)
        body.extend(payload)
        entries[key] = (offset, len(payload), 0)
    directory = len(body)
    body.extend(struct.pack(byte_order + "I", len(ordered)))
    for key, name, payload in ordered:
        offset, size, _ = entries[key]
        body.extend(struct.pack(byte_order + "III", key, offset, size))
        body.extend(name.encode("ascii") + b"\0")
        body.extend(bytes(range(stamp_bytes)))
    body.extend(b"\0" * (-len(body) % 32))
    struct.pack_into("<I", body, 0, directory)
    return bytes(body), entries


class ShaderSourceCrosswalkTests(unittest.TestCase):
    def test_pc_and_xbox_indexes_use_distinct_endian_contracts(self):
        key = zlib.crc32(b"RIBBON") & 0xFFFFFFFF
        pc_index = make_index("<", {key: (4, 12, 0)})
        xbox_index = make_index(">", {key: (4, 12, 0)})
        self.assertEqual(parse_index(pc_index, "<")["ShaderEffects"][key], (4, 12, 0))
        self.assertEqual(parse_index(xbox_index, ">")["ShaderEffects"][key], (4, 12, 0))
        with self.assertRaises(ValueError):
            parse_index(pc_index, ">")

    def test_pc_footer_uses_8_byte_stamp_and_xbox_footer_uses_12(self):
        key = zlib.crc32(b"RIBBON") & 0xFFFFFFFF
        payload = b"test-resource"
        pc_arc, pc_entries = make_arc("<", 8, [(key, "ribbon", payload)])
        xbox_arc, xbox_entries = make_arc(">", 12, [(key, "ribbon", payload)])
        pc_dir, pc_rows = parse_arc_footer(pc_arc, pc_entries, "<", 8)
        xbox_dir, xbox_rows = parse_arc_footer(xbox_arc, xbox_entries, ">", 12)
        self.assertEqual(pc_rows[key][0], "ribbon")
        self.assertEqual(xbox_rows[key][0], "ribbon")
        self.assertEqual(len(pc_rows[key][1]), 8)
        self.assertEqual(len(xbox_rows[key][1]), 12)
        self.assertGreater(pc_dir, 4)
        self.assertGreater(xbox_dir, 4)

    def test_xenos_ps_container_scanner_uses_bounded_extent_and_ctab(self):
        valid = xenos_ps_container()
        raw, rows = scan_xenos_ps_containers(b"prefix" + valid + b"suffix")
        self.assertEqual(raw, 1)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["container_bytes"], len(valid))
        bogus = b"\x10\x2a\x11\x00" + bytes(32)
        self.assertEqual(scan_xenos_ps_containers(bogus), (1, []))

    def test_metadata_crosswalk_reports_shared_and_platform_only_effects(self):
        ribbon = zlib.crc32(b"RIBBON") & 0xFFFFFFFF
        low = zlib.crc32(b"LOWOPAQUE") & 0xFFFFFFFF
        metal = zlib.crc32(b"METAL") & 0xFFFFFFFF
        shared = zlib.crc32(b"SHARED") & 0xFFFFFFFF
        pc_payloads = [
            (ribbon, "Ribbon", b"Ribbon\0" + d3d9_shader(0xFFFE0200) + d3d9_shader(0xFFFF0200)),
            (low, "LowOpaque", b"LowOpaque\0" + d3d9_shader(0xFFFE0200) + d3d9_shader(0xFFFF0200)),
            (shared, "Shared", b"Shared\0"),
        ]
        xbox_payloads = [
            (ribbon, "ribbon", xenos_ps_container()),
            (metal, "metal", xenos_ps_container()),
            (shared, "shared", b"shared\0"),
        ]
        pc_arc, pc_entries = make_arc("<", 8, pc_payloads)
        xbox_arc, xbox_entries = make_arc(">", 12, xbox_payloads)
        pc_index = make_index("<", pc_entries)
        xbox_index = make_index(">", xbox_entries)
        result = audit(pc_index, pc_arc, xbox_index, xbox_arc, require_pinned_sources=False)
        self.assertEqual(result["pc"]["index_shader_effect_records"], 3)
        self.assertEqual(result["pc"]["vs_programs"], 2)
        self.assertEqual(result["pc"]["ps_programs"], 2)
        self.assertEqual(result["xbox"]["validated_xenos_ps_containers"], 2)
        self.assertEqual(result["crosswalk"]["shared_effect_names"], 2)
        self.assertEqual(result["crosswalk"]["shared_shader_program_effect_names"], 1)
        self.assertEqual(result["crosswalk"]["matched_pc_ps_programs"], 1)
        self.assertEqual(result["crosswalk"]["matched_xbox_validated_ps_containers"], 1)
        self.assertEqual(result["crosswalk"]["pc_only_effect_names"], 1)
        self.assertEqual(result["crosswalk"]["xbox_only_effect_names"], 1)
        shared_rows = {row["name"].lower(): row for row in result["crosswalk"]["shared"]}
        self.assertTrue(shared_rows["ribbon"]["resource_crc_matches"])
        self.assertTrue(shared_rows["ribbon"]["ps_count_matches"])
        self.assertEqual(shared_rows["shared"]["metadata_status"], "name_crc_match_no_shader_programs")

    def test_pinned_mode_rejects_non_original_inputs(self):
        key = zlib.crc32(b"RIBBON") & 0xFFFFFFFF
        pc_arc, pc_entries = make_arc("<", 8, [(key, "ribbon", b"ribbon\0" + d3d9_shader(0xFFFE0200) + d3d9_shader(0xFFFF0200))])
        xbox_arc, xbox_entries = make_arc(">", 12, [(key, "ribbon", xenos_ps_container())])
        pc_index = make_index("<", pc_entries)
        xbox_index = make_index(">", xbox_entries)
        with self.assertRaises(ValueError):
            audit(pc_index, pc_arc, xbox_index, xbox_arc, require_pinned_sources=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
