#!/usr/bin/env python3
"""Regression tests for the separate, explicitly non-zero-Xbox XEXRecomp QA package."""
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import package_xexrecomp_qa as qa


def synthetic_amd64_pe(payload=b"Xbox360XEXRecomp HULK_PC_GUEST_IMAGE"):
    image=bytearray(0x200); image[:2]=b"MZ"
    struct.pack_into("<I",image,0x3c,0x80); image[0x80:0x84]=b"PE\0\0"
    struct.pack_into("<H",image,0x84,0x8664); image[0x100:0x100+len(payload)]=payload
    return bytes(image)


class XexRecompQaPackageTests(unittest.TestCase):
    def fixture(self,root):
        build,crt=root/"build",root/"crt"
        project=root/"native_port"/"recompiler"; eor=root/"eor"
        for directory in (build,crt,project,eor): directory.mkdir(parents=True,exist_ok=True)
        (build/"incredible_hulk.exe").write_bytes(synthetic_amd64_pe())
        for name in ("dxcompiler.dll","dxil.dll","FFmpeg-LICENSE.txt","avcodec-62.dll","avutil-60.dll","swresample-6.dll"):
            (build/name).write_bytes(("build:"+name).encode())
        for name in qa.CRT_NAMES: (crt/name).write_bytes(("crt:"+name).encode())
        (project/"LICENSE.upstream.txt").write_text("license\n",encoding="utf-8")
        (project/"XEXRECOMP-QA-README.txt").write_text("qa only\n",encoding="utf-8")
        native=root/"native_port"; (native/"incredible_hulk.toml").write_text("vsync=false\n",encoding="utf-8")
        inventory={}
        for name in qa.EOR_SOURCE_FILES:
            payload=("eor:"+name).encode(); (eor/name).write_bytes(payload)
            inventory[name]=(len(payload),hashlib.sha256(payload).hexdigest())
        return build,crt,project,eor,inventory

    def test_candidate_packages_embedded_guest_as_nonzero_xbox_qa_only(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td); build,crt,project,eor,inventory=self.fixture(root); output=root/"candidate.zip"
            with patch.dict(qa.EOR_SOURCE_FILES,inventory,clear=True):
                qa.package(build,crt,project,output,"a"*40,"b"*40,eor)
                names=qa.verify_archive(output,"a"*40,"b"*40)
            self.assertIn("incredible_hulk.exe",names)
            self.assertNotIn("incredible_hulk.dll",names)
            self.assertIn("eor_offline/HEORMAT2.bin",names)
            self.assertFalse(any(Path(n).suffix.casefold() in qa.FORBIDDEN_SUFFIXES for n in names))
            with zipfile.ZipFile(output) as archive: manifest=json.loads(archive.read(qa.MANIFEST))
            self.assertEqual(manifest["runtime_status"],"xexrecomp_usa_qa_candidate")
            self.assertFalse(manifest["zero_xbox_compatible"])
            self.assertFalse(manifest["gameplay_certified"])
            self.assertEqual(manifest["guest_runtime"],"Xbox360XEXRecomp")
            self.assertEqual(manifest["game_code_linkage"],"static_builtin")

    def test_candidate_rejects_rexglue_runtime(self):
        with self.assertRaisesRegex(ValueError,"ReXGlue"):
            qa.audit_amd64_pe(synthetic_amd64_pe(b"rexruntime.dll"))

    def test_candidate_rejects_non_amd64_pe(self):
        image=bytearray(synthetic_amd64_pe()); struct.pack_into("<H",image,0x84,0x1f0)
        with self.assertRaisesRegex(ValueError,"not AMD64"): qa.audit_amd64_pe(image)


    def test_static_builtin_mode_rejects_an_unselected_game_code_dll(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td); build,crt,project,eor,inventory=self.fixture(root)
            (build/"incredible_hulk.dll").write_bytes(synthetic_amd64_pe(b"static mode must not silently bundle this"))
            output=root/"candidate.zip"
            with patch.dict(qa.EOR_SOURCE_FILES,inventory,clear=True):
                with self.assertRaisesRegex(ValueError,"Static built-in linkage"):
                    qa.package(build,crt,project,output,"a"*40,"b"*40,eor,"static_builtin")

    def test_split_dll_mode_includes_and_audits_required_game_code_dll(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td); build,crt,project,eor,inventory=self.fixture(root)
            code_dll=build/"incredible_hulk.dll"
            code_dll.write_bytes(synthetic_amd64_pe(b"required PPC game-code library"))
            output=root/"candidate.zip"
            with patch.dict(qa.EOR_SOURCE_FILES,inventory,clear=True):
                qa.package(build,crt,project,output,"a"*40,"b"*40,eor,"split_dll")
                names=qa.verify_archive(output,"a"*40,"b"*40)
            self.assertIn("incredible_hulk.dll",names)
            with zipfile.ZipFile(output) as archive:
                manifest=json.loads(archive.read(qa.MANIFEST))
                self.assertEqual(manifest["game_code_linkage"],"split_dll")
                self.assertEqual(archive.read("incredible_hulk.dll"),code_dll.read_bytes())

    def test_split_dll_mode_requires_the_game_code_dll(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td); build,crt,project,eor,inventory=self.fixture(root)
            output=root/"candidate.zip"
            with patch.dict(qa.EOR_SOURCE_FILES,inventory,clear=True):
                with self.assertRaisesRegex(ValueError,"requires the built incredible_hulk.dll"):
                    qa.package(build,crt,project,output,"a"*40,"b"*40,eor,"split_dll")

    def test_candidate_rejects_unallowlisted_member_even_with_manifest_hash(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td); build,crt,project,eor,inventory=self.fixture(root)
            output=root/"candidate.zip"
            with patch.dict(qa.EOR_SOURCE_FILES,inventory,clear=True):
                qa.package(build,crt,project,output,"a"*40,"b"*40,eor)
            rewritten=root/"rewritten.zip"
            with zipfile.ZipFile(output) as source, zipfile.ZipFile(rewritten,"w") as target:
                rows={name:source.read(name) for name in source.namelist()}
                rows["unlisted.dll"]=b"unexpected"
                manifest=json.loads(rows[qa.MANIFEST])
                manifest["sha256"]["unlisted.dll"]=hashlib.sha256(rows["unlisted.dll"]).hexdigest()
                rows[qa.MANIFEST]=json.dumps(manifest,indent=2,sort_keys=True).encode()+b"\n"
                for name,payload in rows.items(): target.writestr(name,payload)
            with self.assertRaisesRegex(ValueError,"unallowlisted"):
                qa.verify_archive(rewritten,"a"*40,"b"*40)

    def test_candidate_rejects_loose_xex_member(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td); build,crt,project,eor,inventory=self.fixture(root); output=root/"candidate.zip"
            with patch.dict(qa.EOR_SOURCE_FILES,inventory,clear=True):
                qa.package(build,crt,project,output,"a"*40,"b"*40,eor)
            with zipfile.ZipFile(output,"a") as archive: archive.writestr("default.xex",b"not shipped")
            with self.assertRaisesRegex(ValueError,"manifest|loose Xbox"):
                qa.verify_archive(output,"a"*40,"b"*40)

    def test_final_zero_xbox_package_gate_remains_separate(self):
        source=(Path(__file__).resolve().parent/"package_runtime.py").read_text(encoding="utf-8")
        self.assertIn("audit_executable_bytes",source)
        self.assertIn("zero_xbox_native_win64_candidate",source)


if __name__=="__main__": unittest.main(verbosity=2)
