#!/usr/bin/env python3
import hashlib
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from stage_hulk_pc_retail_sidecar import (
    ARCHIVES, GENERATION, stage, parse_pc_index, build_map
)

GROUPS_26 = (
    "Objects", "QuickDatas", "QDMetadatas", "PclEffects", "Actions", "Skeletons",
    "Models", "Havoks", "HavokMopps", "NavMeshes", "Animations", "Fonts",
    "Shaders", "ShaderEffects", "Textures", "Sounds", "PS2Sounds", "Samples",
    "AudioStreams", "Binaries", "TexStreams", "SurfaceDatas", "ToneMapCurves",
    "Datasets", "FmodProjects", "WaveBanks",
)


def pack_index(groups):
    output = bytearray(4 + 4 * 53)
    offsets = []
    for name, entries in groups:
        offsets.append(len(output))
        raw = name.encode("ascii") + b"\0"
        output.extend(raw)
        output.extend(bytes((-len(raw)) % 4))
        offsets.append(len(output))
        ids = sorted(entries)
        output.extend(struct.pack("<I", len(ids)))
        for key in ids:
            output.extend(struct.pack("<I", key))
        for key in ids:
            output.extend(struct.pack("<III", *entries[key]))
    offsets.append(len(output))
    output.extend(struct.pack("<I", 1000))
    struct.pack_into("<I", output, 0, 52)
    struct.pack_into("<53I", output, 4, *offsets)
    return bytes(output)


def make_arc(key):
    payload = b"X"
    directory = 4 + len(payload)
    footer = (struct.pack("<I", 1) + struct.pack("<III", key, 4, len(payload)) +
              b"fixture_resource\0" + bytes(8))
    arc = bytearray(struct.pack("<I", directory) + payload + footer)
    arc.extend(bytes((-len(arc)) % 32))
    return bytes(arc)


class RetailSidecarTests(unittest.TestCase):
    def make_generation(self, root):
        source = root / "source"
        source.mkdir()
        expected = {}
        group_props = {group: {} for group in GROUPS_26}
        key = 100
        for group, filename in ARCHIVES:
            data = make_arc(key)
            (source / filename).write_bytes(data)
            group_props[group] = {key: (4, 1, 0)}
            expected[filename] = {
                "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest(), "records": 1
            }
            key += 1
        index = pack_index([(name, group_props[name]) for name in GROUPS_26])
        (source / "index.ind").write_bytes(index)
        expected["index.ind"] = {
            "bytes": len(index), "sha256": hashlib.sha256(index).hexdigest()
        }
        manifest = {
            "generation": GENERATION, "installation_approved": False,
            "runtime_verified": False,
            "bytes": sum(row["bytes"] for row in expected.values()),
            "archive_files": expected,
        }
        manifest_path = root / "manifest485.json"
        manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
        return source, manifest_path, manifest

    def test_stages_all_nineteen_archives_byte_identically(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, manifest_path, manifest = self.make_generation(root)
            output = root / "out"
            report = stage(source, manifest_path, output)
            self.assertEqual(report["archive_count"], 19)
            self.assertLess(report["map_bytes"], 512)
            self.assertEqual(report["total_bytes"], manifest["bytes"])
            staged = output / "HulkBridge" / "Data"
            for name, pin in manifest["archive_files"].items():
                target = staged / name
                self.assertTrue(target.is_file())
                self.assertEqual(target.stat().st_size, pin["bytes"])
                self.assertEqual(hashlib.sha256(target.read_bytes()).hexdigest(), pin["sha256"])
            self.assertEqual((output / "HulkBridge" / "HulkBridge.map").read_bytes(), build_map())
            self.assertFalse(report["runtime_verified"])
            self.assertFalse(report["installation_approved"])

    def test_missing_archive_rejected_before_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, manifest_path, _ = self.make_generation(root)
            (source / "TONEMAPC.ARC").unlink()
            output = root / "out"
            with self.assertRaises(ValueError):
                stage(source, manifest_path, output)
            self.assertFalse(output.exists())

    def test_wrong_archive_sha_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, manifest_path, manifest = self.make_generation(root)
            manifest["archive_files"]["OBJECTS.ARC"]["sha256"] = "0" * 64
            manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
            with self.assertRaises(ValueError):
                stage(source, manifest_path, root / "out")

    def test_extra_nonempty_index_group_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, manifest_path, manifest = self.make_generation(root)
            groups = parse_pc_index((source / "index.ind").read_bytes())
            changed = []
            for name, props in groups:
                changed.append((name, {123456: (4, 1, 0)} if name == "TexStreams" else props))
            index = pack_index(changed)
            (source / "index.ind").write_bytes(index)
            manifest["archive_files"]["index.ind"] = {
                "bytes": len(index), "sha256": hashlib.sha256(index).hexdigest()
            }
            manifest["bytes"] = sum(row["bytes"] for row in manifest["archive_files"].values())
            manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
            with self.assertRaises(ValueError):
                stage(source, manifest_path, root / "out")


if __name__ == "__main__":
    unittest.main(verbosity=2)
