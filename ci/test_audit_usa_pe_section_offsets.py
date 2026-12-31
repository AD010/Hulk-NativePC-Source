from __future__ import annotations
import json
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from unittest.mock import patch
import audit_usa_pe_section_offsets as audit_module
from audit_usa_pe_section_offsets import observe_guest_instruction, ppc_bl_target, section_file_offset, section_loaded_offset

class UsaPeSectionOffsetTests(unittest.TestCase):
    def test_file_offset_uses_pointer_to_raw_data(self):
        sections={".text":{"rva":0x1B2000,"virtual_size":0xBAF523,
                           "raw_size":0xBAF600,"raw_ptr":0x1A6600}}
        offset,name=section_file_offset(sections,0x82000000,0x824CC9B8)
        self.assertEqual(name,".text")
        self.assertEqual(offset,0x4C0FB8)
        self.assertNotEqual(offset,0x824CC9B8-0x82000000)

    def test_loaded_rva_coordinate_is_not_a_pe_file_offset(self):
        sections={".text":{"rva":0x1B2000,"virtual_size":0xBAF523,
                           "raw_size":0xBAF600,"raw_ptr":0x1A6600}}
        offset,name=section_loaded_offset(sections,0x82000000,0x824CC9B8,4)
        self.assertEqual(name,".text")
        self.assertEqual(offset,0x4CC9B8)
        self.assertNotEqual(offset,section_file_offset(sections,0x82000000,0x824CC9B8)[0])

    def test_disk_file_coordinate_is_not_xex_loaded_coordinate(self):
        sections={".text":{"rva":0x1B2000,"virtual_size":0xBAF523,"raw_size":0xBAF600,"raw_ptr":0x1A6600}}
        file_off,_=section_file_offset(sections,0x82000000,0x824CC9B8)
        loaded_off,_=section_loaded_offset(sections,0x82000000,0x824CC9B8,4)
        self.assertEqual(file_off,0x4C0FB8)
        self.assertEqual(loaded_off,0x4CC9B8)
        self.assertNotEqual(file_off,loaded_off)

    def test_virtual_zero_fill_exists_only_in_loaded_image_coordinate_space(self):
        sections={".text":{"rva":0x1000,"virtual_size":0x2000,
                           "raw_size":0x1000,"raw_ptr":0x400}}
        with self.assertRaisesRegex(ValueError,"not file-backed"):
            section_file_offset(sections,0x82000000,0x82002000)
        self.assertEqual(
            section_loaded_offset(sections,0x82000000,0x82002000,4),
            (0x2000,".text"),
        )

    def test_retracted_callsite_words_are_observed_without_semantic_gate(self):
        base=0x82000000
        sections={".text":{"rva":0x1000,"virtual_size":0x1000,"raw_size":0x1000,"raw_ptr":0x400}}
        image=bytearray(0x3000)
        image[0x400:0x404]=(0x48000001).to_bytes(4,"big")
        observed=observe_guest_instruction(bytes(image),sections,base,base+0x1000)
        self.assertEqual(observed["instruction_word"],"0x48000001")
        self.assertEqual(observed["decoded_bl_target"],"0x82001000")
        image[0x400:0x404]=(0x81230010).to_bytes(4,"big")
        observed=observe_guest_instruction(bytes(image),sections,base,base+0x1000)
        self.assertEqual(observed["instruction_word"],"0x81230010")
        self.assertIsNone(observed["decoded_bl_target"])
        self.assertIsNone(ppc_bl_target(0x38E100C0,0x824F4E34))

    def test_retracted_observation_rejects_unmapped_or_unaligned_address(self):
        sections={".text":{"rva":0x1000,"virtual_size":0x1000,"raw_size":0x1000,"raw_ptr":0x400}}
        image=bytes(0x3000)
        with self.assertRaisesRegex(ValueError,"unique PE file section"):
            observe_guest_instruction(image,sections,0x82000000,0x82002000)
        with self.assertRaisesRegex(ValueError,"unaligned"):
            observe_guest_instruction(image,sections,0x82000000,0x82001002)

    def test_cli_serializes_retracted_address_observations(self):
        fixture={
            "status":"PASS_SECTION_CORRECT_PE_FILE_IMAGE",
            "prior_window_count":17,
            "prior_hashes_matching_correct_pe_file_bytes":0,
            "prior_windows":[{"correct_pe_file_sha256":"a"*64}],
            "sphere_vftable":{"targets":[0x82001000]*16},
            "direct_bl_instruction_count":3,
            "retracted_address_observations":{
                "0x824ED2F8":{
                    "instruction_word":"0x60000000",
                    "decoded_bl_target":None,
                    "semantic_claim":"WITHDRAWN_RAW_PE_OFFSET_AUDIT",
                }
            },
        }
        with tempfile.TemporaryDirectory() as directory:
            image=Path(directory)/"basefile.bin"
            report=Path(directory)/"report.json"
            image.write_bytes(b"MZ")
            stdout=StringIO()
            argv=["audit_usa_pe_section_offsets.py","--mapped-image",str(image),"--json-out",str(report)]
            with patch.object(audit_module,"audit",return_value=fixture), patch("sys.argv",argv):
                with redirect_stdout(stdout):
                    status=audit_module.main()
            self.assertEqual(status,0)
            written=json.loads(report.read_text(encoding="utf-8"))
            self.assertEqual(written["retracted_address_observations"],fixture["retracted_address_observations"])
            summary=json.loads(stdout.getvalue())
            self.assertEqual(summary["retracted_address_observations"],fixture["retracted_address_observations"])
            self.assertTrue(summary["section_raw_offsets_are_authoritative"])

    def test_relative_bl_displacement(self):
        self.assertEqual(ppc_bl_target(0x48000009,0x1000),0x1008)

if __name__=="__main__":
    unittest.main(verbosity=2)
