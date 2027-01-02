#!/usr/bin/env python3
from __future__ import annotations

import struct
import unittest

from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

from audit_usa_havok_worker_dispatch import (
    AuditError,
    decode_direct_branch,
    disassemble_window,
    parse_pdata,
    pdata_owner,
    scan_direct_bl_callers,
    read_candidate_code_window,
    read_candidate_data,
    read_candidate_lead,
    FUNCTION_LEADS,
    DATA_LEADS,
    DIRECT_CALL_TARGETS,
)
from hulk_xex_basefile_image import XEXBasefileImage, XEXBasefileError


BASE = 0x82000000
TEXT_RVA = 0x1000
TEXT_RAW = 0x400
PDATA_RVA = 0x2000
PDATA_RAW = 0x600
TEXT_BYTES = 0x100
PDATA_BYTES = 0x20


def make_pe() -> bytes:
    data = bytearray(0x3000)
    data[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", data, 0x3C, nt)
    data[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", data, nt + 4, 0x01F2, 2)
    struct.pack_into("<H", data, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", data, optional, 0x010B)
    struct.pack_into("<I", data, optional + 28, BASE)
    struct.pack_into("<II", data, optional + 32, 0x1000, 0x200)
    struct.pack_into("<I", data, optional + 56, 0x3000)
    struct.pack_into("<I", data, optional + 60, 0x400)

    section = optional + 0xE0
    data[section:section + 8] = b".text\0\0\0"
    struct.pack_into("<IIII", data, section + 8,
                     TEXT_BYTES, TEXT_RVA, TEXT_BYTES, TEXT_RAW)
    section += 40
    data[section:section + 8] = b".pdata\0\0"
    struct.pack_into("<IIII", data, section + 8,
                     PDATA_BYTES, PDATA_RVA, PDATA_BYTES, PDATA_RAW)

    # Raw-pointer position is a decoy; XEX guest bytes live at VA-ImageBase.
    data[TEXT_RAW:TEXT_RAW + TEXT_BYTES] = bytes([0xA5]) * TEXT_BYTES
    code = bytearray(bytes.fromhex(
        "7D8802A6"  # mflr r12
        "9421FFF0"  # stwu r1,-16(r1)
        "48000019"  # bl owner+0x20
        "60000000"  # nop
    ))
    code.extend(bytes.fromhex("60000000") * 4)
    code.extend(bytes.fromhex("4E800020"))  # blr at owner+0x20
    code.extend(bytes.fromhex("60000000") * 7)
    data[TEXT_RVA:TEXT_RVA + len(code)] = code

    # One 64-byte PData interval starting at the .text RVA.
    struct.pack_into(">II", data, PDATA_RVA, BASE + TEXT_RVA, (16 << 8) | 2)
    return bytes(data)


class HavokWorkerXexBasefileAddressingTests(unittest.TestCase):
    def setUp(self):
        self.raw = make_pe()
        self.pe = XEXBasefileImage.parse(
            self.raw, expected_base=BASE, expected_machine=0x01F2
        )
        self.rows, self.pdata_report = parse_pdata(self.pe)

    def test_pdata_and_worker_lead_use_xex_guest_basefile_offsets(self):
        owner = BASE + TEXT_RVA
        row = pdata_owner(self.rows, owner + 8)
        self.assertEqual(row["start"], owner)
        self.assertEqual(self.pdata_report["function_count"], 1)

        lead = read_candidate_lead(
            self.pe, self.rows, "synthetic_worker_entry", owner + 8
        )
        self.assertEqual(lead["basefile_offset"], "0x1008")
        self.assertEqual(lead["file_offset"], lead["basefile_offset"])
        self.assertEqual(lead["word"], "0x48000019")
        self.assertEqual(lead["pdata_owner"], f"0x{owner:08X}..0x{owner + 0x40:08X}")
        self.assertEqual(lead["semantic_role"], "UNASSIGNED")
        self.assertEqual(self.pe.basefile_offset(owner + 8), TEXT_RVA + 8)
        self.assertEqual(self.pe.file_offset(owner + 8), self.pe.basefile_offset(owner + 8))
        self.assertEqual(self.pe.section(".text").raw_pointer, TEXT_RAW)
        self.assertNotEqual(self.raw[TEXT_RAW + 8:TEXT_RAW + 12], self.raw[TEXT_RVA + 8:TEXT_RVA + 12])

    def test_ppc_window_disassembly_uses_xex_guest_basefile_bytes_and_owner_joins(self):
        owner = BASE + TEXT_RVA
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        result = disassemble_window(
            self.pe, self.rows, owner, owner + 0x40, decoder
        )
        self.assertEqual(result["basefile_offset"], "0x1000")
        self.assertEqual(result["file_offset"], result["basefile_offset"])
        self.assertEqual(result["code_sha256"], __import__("hashlib").sha256(
            self.raw[TEXT_RVA:TEXT_RVA + 0x40]
        ).hexdigest())
        self.assertEqual(result["undecoded_word_count"], 0)
        self.assertIn(f"0x{owner + 0x20:08X}", result["return_sites"])
        self.assertEqual(len(result["direct_branch_edges"]), 1)
        branch = result["direct_branch_edges"][0]
        self.assertEqual(branch["site"], f"0x{owner + 8:08X}")
        self.assertEqual(branch["target"], f"0x{owner + 0x20:08X}")
        self.assertEqual(branch["target_pdata_owner"], f"0x{owner:08X}..0x{owner + 0x40:08X}")

    def test_candidate_code_windows_are_redissected_from_xex_guest_bytes(self):
        owner = BASE + TEXT_RVA
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        window = read_candidate_code_window(
            self.pe, self.rows, decoder, "synthetic_copy_helper", owner, 0x40
        )
        self.assertEqual(window["basefile_offset"], "0x1000")
        self.assertEqual(window["file_offset"], window["basefile_offset"])
        self.assertEqual(window["pdata_owner"], f"0x{owner:08X}..0x{owner + 0x40:08X}")
        self.assertEqual(window["disassembly"]["undecoded_word_count"], 0)
        self.assertEqual(window["semantic_role"], "UNASSIGNED")

    def test_cp372_window_must_not_cross_its_pdata_owner(self):
        owner = BASE + TEXT_RVA
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        with self.assertRaisesRegex(AuditError, "crosses its PData owner boundary"):
            read_candidate_code_window(
                self.pe,self.rows,decoder,"crossing_copy_candidate",owner,0x44
            )

    def test_direct_bl_callers_are_recounted_from_xex_guest_text(self):
        owner = BASE + TEXT_RVA
        callers = scan_direct_bl_callers(self.pe,self.rows,owner+0x20)
        self.assertEqual(len(callers),1)
        self.assertEqual(callers[0]["site"],f"0x{owner+8:08X}")
        self.assertEqual(callers[0]["basefile_offset"],"0x1008")
        self.assertEqual(callers[0]["file_offset"],callers[0]["basefile_offset"])
        self.assertEqual(callers[0]["word"],"0x48000019")
        self.assertEqual(callers[0]["pdata_owner"],f"0x{owner:08X}..0x{owner+0x40:08X}")
        self.assertEqual(callers[0]["semantic_role"],"UNASSIGNED")

    def test_candidate_data_words_are_read_from_xex_guest_basefile(self):
        result = read_candidate_data(
            self.pe, self.rows, "synthetic_table", BASE + TEXT_RVA, 16
        )
        self.assertEqual(result["basefile_offset"], "0x1000")
        self.assertEqual(result["file_offset"], result["basefile_offset"])
        self.assertEqual(result["words"][0], "0x7D8802A6")
        self.assertEqual(result["section"], ".text")
        self.assertEqual(result["semantic_role"], "UNASSIGNED")

    def test_cp401_reinstates_havok_basefile_leads_without_semantic_promotion(self):
        # CP401 establishes that these historical leads are guest VAs in the
        # decompressed XEX basefile, not conventional PE raw-file coordinates.
        # Keep them in the audit scope without promoting worker/callback
        # semantics, native Havok ABI or production gameplay equivalence.
        self.assertIn(
            ("cp335_worker_entry_lead", 0x82530990),
            FUNCTION_LEADS,
        )
        self.assertIn(
            ("cp340_queue_completion_lead", 0x828E77E0),
            FUNCTION_LEADS,
        )
        self.assertIn(
            ("cp334_job_pop_callback_lead", 0x8253D868),
            FUNCTION_LEADS,
        )
        self.assertIn(
            ("cp341_finish_job_callback_lead", 0x8253DF88),
            FUNCTION_LEADS,
        )
        self.assertIn(
            ("cp335_dispatch_table_candidate", 0x82530A4C, 15 * 4),
            DATA_LEADS,
        )
        self.assertIn(
            ("cp334_job_pop_dispatch_table_candidate", 0x8253D8D8, 15 * 4),
            DATA_LEADS,
        )
        self.assertIn(
            ("cp340_queue_trace_wrapper_target", 0x828E77E0),
            DIRECT_CALL_TARGETS,
        )

    def test_direct_branch_decoder_retains_link_and_target(self):
        pc = BASE + TEXT_RVA + 8
        decoded = decode_direct_branch(pc, 0x48000019)
        self.assertEqual(decoded["form"], "I")
        self.assertEqual(decoded["target"], BASE + TEXT_RVA + 0x20)
        self.assertTrue(decoded["link"])

    def test_rejects_virtual_tail_not_backed_by_the_file(self):
        with self.assertRaises(XEXBasefileError):
            self.pe.file_offset(BASE + TEXT_RVA + TEXT_BYTES, 4)


if __name__ == "__main__":
    unittest.main(verbosity=2)
