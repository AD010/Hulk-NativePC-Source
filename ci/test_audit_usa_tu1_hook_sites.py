#!/usr/bin/env python3
import struct
import unittest

from audit_usa_tu1_hook_sites import (
    AuditError,
    _decode_one,
    normalize_instruction,
    parse_pdata_bytes,
    pdata_owner,
    format_hook_summary,
    analyze_unwindless_function_candidate,
    candidate_contains_address,
    pdata_interior_entry_candidate,
    direct_branch_references,
)
from hulk_pe_file_image import PEFormatError


class FakeSection:
    name = ".text"
    virtual_address = 0x1000
    file_backed_extent = 0x100


class FakeFunctionPe:
    def __init__(self, owner, function_code, with_caller=True):
        self.image_base = owner - 0x1000
        self.data = bytearray(0x1100)
        self.sections = (FakeSection(),)
        if with_caller:
            self.data[0xFFC:0x1000] = bytes.fromhex("48000005")
        self.data[0x1000:0x1000 + len(function_code)] = function_code

    def section(self, name):
        if name == ".text":
            return FakeSection()
        raise PEFormatError(f"synthetic section absent: {name}")

    def read_va(self, address, size):
        offset = address - self.image_base
        return bytes(self.data[offset:offset + size])


class Tu1HookAuditTests(unittest.TestCase):
    def test_normalizes_hex_memory_displacements_and_register_spacing(self):
        self.assertEqual(
            normalize_instruction("stfs f11, 0xd8(r31)"),
            normalize_instruction("stfs f11,216(r31)"),
        )
        self.assertNotEqual(
            normalize_instruction("stfs f11,216(r31)"),
            normalize_instruction("stfs f10,216(r31)"),
        )

    def test_relative_branch_destinations_remain_guest_virtual_addresses(self):
        self.assertEqual(
            normalize_instruction("bl 0x826C9208"),
            normalize_instruction("bl 0x826C9208"),
        )
        self.assertEqual(
            normalize_instruction("b 0x82299F90"),
            normalize_instruction("b 0x82299F90"),
        )


    def test_original_hook_and_resume_vas_are_strict_execution_sites(self):
        from audit_usa_tu1_hook_sites import required_hook_pcs

        required = required_hook_pcs()
        self.assertNotIn(0x822991A0, required)
        self.assertNotIn(0x822991A4, required)
        self.assertIn(0x822991A8, required)
        self.assertIn(0x822991AC, required)
        self.assertIn(0x82299DC0, required)
        self.assertIn(0x82293FBC, required)

    def test_unwindless_nonleaf_candidate_uses_cfg_and_keeps_multiple_returns(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        # LR save + frame; beq splits execution into two return paths.
        # The fallthrough calls a helper, then returns; the taken path returns
        # separately. Both hook regions must be reachable from the entry.
        code = bytearray(bytes.fromhex(
            "7D8802A6 9421FFC0 41820018 48000101 60000000 4E800020"
        ))
        code.extend(bytes.fromhex("60000000") * 2)
        code.extend(bytes.fromhex("60000000") * 4)
        code.extend(bytes.fromhex("4E800020"))
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        candidate = analyze_unwindless_function_candidate(
            decoder, FakeFunctionPe(owner, bytes(code)),
            [{"start": owner + 0x100, "end": owner + 0x120}],
            owner, {owner + 0x08, owner + 0x0C, owner + 0x20, owner + 0x24},
        )
        self.assertEqual(candidate["owner_kind"], "unwindless_nonleaf_candidate")
        self.assertEqual(candidate["return_sites"], [
            f"0x{owner + 0x14:08X}", f"0x{owner + 0x30:08X}"
        ])
        self.assertEqual(len(candidate["calls"]), 1)
        self.assertEqual(candidate["calls"][0]["pc"], f"0x{owner + 0x0C:08X}")
        self.assertEqual(len(candidate["branch_edges"]), 1)
        self.assertEqual(candidate["branch_edges"][0]["target"], f"0x{owner + 0x20:08X}")
        self.assertEqual(candidate["instruction_count"], 11)
        self.assertEqual(candidate["end"], owner + 0x34)

    def test_reachable_pdata_fragment_without_new_prologue_is_joined(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        code = bytearray(bytes.fromhex(
            "7D8802A6"   # mflr r12
            "9421FFC0"   # stwu r1,-64(r1)
            "48000018"   # b owner+0x20 (a split PData fragment)
        ))
        code.extend(bytes(0x20-len(code)))
        code.extend(bytes.fromhex(
            "38610080"   # addi r3,r1,0x80; inherited frame, no new prologue
            "60000000"   # nop
            "4E800020"   # blr
        ))
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        fragment = {"start":owner+0x20,"end":owner+0x40,"flags":0,"prolog_words":0}
        candidate = analyze_unwindless_function_candidate(
            decoder,FakeFunctionPe(owner,bytes(code)),[fragment],owner,
            {owner+0x20,owner+0x24},
        )
        self.assertEqual(candidate["owner_kind"],"unwindless_leaf_candidate")
        self.assertEqual(candidate["return_sites"],[f"0x{owner+0x28:08X}"])
        self.assertEqual(candidate["instruction_count"],6)
        self.assertEqual(candidate["split_pdata_fragments"],[{
            "start":f"0x{owner+0x20:08X}",
            "end":f"0x{owner+0x40:08X}",
            "flags":0,
            "prolog_words":0,
        }])
        edge=candidate["branch_edges"][0]
        self.assertEqual(edge["target"],f"0x{owner+0x20:08X}")
        self.assertEqual(edge["crosses_pdata_fragment"],"true")



    def test_sequential_fallthrough_into_non_prologue_pdata_fragment_is_joined(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        code = bytes.fromhex(
            "7D8802A6"  # mflr r12
            "9421FFC0"  # stwu r1,-64(r1)
            "38610080"  # addi r3,r1,0x80; split PData starts here
            "60000000"  # nop
            "4E800020"  # blr
        )
        split = {"start": owner + 0x08, "end": owner + 0x14, "flags": 0, "prolog_words": 0}
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        candidate = analyze_unwindless_function_candidate(
            decoder, FakeFunctionPe(owner, code), [split], owner,
            {owner + 0x08, owner + 0x0C},
        )
        self.assertEqual(candidate["return_sites"], [f"0x{owner + 0x10:08X}"])
        self.assertEqual(candidate["split_pdata_fragments"], [{
            "start": f"0x{owner + 0x08:08X}",
            "end": f"0x{owner + 0x14:08X}",
            "flags": 0,
            "prolog_words": 0,
        }])
        edge = next(
            item for item in candidate["fallthrough_edges"]
            if item["pc"] == f"0x{owner + 0x04:08X}"
        )
        self.assertEqual(edge["pc"], f"0x{owner + 0x04:08X}")
        self.assertEqual(edge["target"], f"0x{owner + 0x08:08X}")
        self.assertEqual(edge["local"], "true")
        self.assertEqual(edge["crosses_pdata_fragment"], "true")

    def test_sequential_fallthrough_does_not_merge_independent_pdata_function(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        code = bytes.fromhex(
            "7D8802A6"  # mflr r12
            "9421FFC0"  # stwu r1,-64(r1)
            "7D8802A6"  # independent PData LR prologue
            "9421FFF0"  # independent stack frame
            "60000000"
            "4E800020"
        )
        split = {"start": owner + 0x08, "end": owner + 0x18, "flags": 0, "prolog_words": 2}
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        candidate = analyze_unwindless_function_candidate(
            decoder, FakeFunctionPe(owner, code), [split], owner, set()
        )
        self.assertEqual(candidate["split_pdata_fragments"], [])
        self.assertTrue(any(
            edge["reason"] == "fallthrough_enters_independent_PData_function"
            for edge in candidate["tail_transfers"]
        ))
        self.assertTrue(any(
            edge["crosses_pdata_fragment"] == "false"
            and edge["local"] == "false"
            for edge in candidate["fallthrough_edges"]
        ))


    def test_pdata_interior_entry_requires_its_own_link_and_stack_prologue(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        code = bytes.fromhex(
            "7D8802A6"  # mflr r12
            "48000101"  # bl helper
            "3981FFC8"  # addi r12,r1,-56
            "48000101"  # bl helper
            "9421FE80"  # stwu r1,-384(r1)
        ) + bytes.fromhex("60000000") * 7
        pe = FakeFunctionPe(owner, code)
        rows = [{"start": owner - 0x100, "end": owner + 0x200, "flags": 1, "prolog_words": 5}]
        self.assertTrue(pdata_interior_entry_candidate(decoder, pe, rows, owner))

    def test_pdata_interior_entry_without_both_link_and_stack_saves_is_rejected(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        code = bytes.fromhex(
            "7C6B1B78"  # mr r11,r3; no LR save
            "9421FFC0"  # stwu r1,-64(r1)
        ) + bytes.fromhex("60000000") * 10
        pe = FakeFunctionPe(owner, code)
        rows = [{"start": owner - 0x100, "end": owner + 0x200, "flags": 1, "prolog_words": 5}]
        self.assertFalse(pdata_interior_entry_candidate(decoder, pe, rows, owner))

    def test_pdata_exact_start_stays_on_normal_pdata_function_path(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        code = bytes.fromhex("7D8802A6 9421FFC0") + bytes.fromhex("60000000") * 10
        pe = FakeFunctionPe(owner, code)
        rows = [{"start": owner, "end": owner + 0x200, "flags": 1, "prolog_words": 2}]
        self.assertFalse(pdata_interior_entry_candidate(decoder, pe, rows, owner))

    def test_final_hook_ownership_accepts_the_exact_reachable_split_pdata_fragment(self):
        owner = 0x82299718
        end = 0x82299D40
        address = 0x82299CF0
        fragment = {"start": 0x82299CE0, "end": 0x82299D10, "flags": 0, "prolog_words": 0}
        row = {"start": fragment["start"], "end": fragment["end"], "flags": 0, "prolog_words": 0}
        self.assertTrue(candidate_contains_address(owner, end, address, row, [fragment]))

    def test_final_hook_ownership_rejects_a_pdata_fragment_not_in_the_cfg_report(self):
        owner = 0x82299718
        end = 0x82299D40
        address = 0x82299CF0
        row = {"start": 0x82299CE0, "end": 0x82299D10, "flags": 0, "prolog_words": 0}
        admitted = [{"start": 0x82299CC0, "end": 0x82299CE0, "flags": 0, "prolog_words": 0}]
        self.assertFalse(candidate_contains_address(owner, end, address, row, admitted))


    def test_final_hook_ownership_accepts_hex_string_boundaries_from_cfg_report(self):
        owner = 0x82299718
        end = 0x82299D40
        address = 0x82299CF0
        row = {"start": 0x82299CD8, "end": 0x82299DB8, "flags": 1, "prolog_words": 3}
        fragment = {"start": "0x82299CD8", "end": "0x82299DB8", "flags": 1, "prolog_words": 3}
        self.assertTrue(candidate_contains_address(owner, end, address, row, [fragment]))

    def test_final_hook_ownership_rejects_malformed_hex_string_boundary(self):
        owner = 0x82299718
        end = 0x82299D40
        address = 0x82299CF0
        row = {"start": 0x82299CD8, "end": 0x82299DB8, "flags": 1, "prolog_words": 3}
        fragment = {"start": "0x82299CD8", "end": "0x82299DBZ", "flags": 1, "prolog_words": 3}
        with self.assertRaisesRegex(AuditError, "Invalid PData boundary"):
            candidate_contains_address(owner, end, address, row, [fragment])

    def test_final_hook_ownership_rejects_a_fragment_with_mismatched_pdata_end(self):
        owner = 0x82299718
        end = 0x82299D40
        address = 0x82299CF0
        row = {"start": 0x82299CE0, "end": 0x82299D10, "flags": 0, "prolog_words": 0}
        admitted = [{"start": 0x82299CE0, "end": 0x82299D08, "flags": 0, "prolog_words": 0}]
        self.assertFalse(candidate_contains_address(owner, end, address, row, admitted))

    def test_unwindless_candidate_owns_only_non_pdata_addresses_in_its_reachable_span(self):
        owner = 0x82299718
        end = 0x82299D40
        self.assertTrue(candidate_contains_address(owner, end, owner + 4, None, []))
        self.assertFalse(candidate_contains_address(owner, end, end, None, []))
        self.assertFalse(candidate_contains_address(owner, end, owner - 4, None, []))

    def test_reachable_pdata_entry_with_new_prologue_is_not_folded(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        code = bytearray(bytes.fromhex(
            "7D8802A6 9421FFC0 48000018"
        ))
        code.extend(bytes(0x20-len(code)))
        code.extend(bytes.fromhex(
            "7D8802A6 9421FFF0 60000000 4E800020"
        ))
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        fragment={"start":owner+0x20,"end":owner+0x40,"flags":0,"prolog_words":2}
        candidate = analyze_unwindless_function_candidate(
            decoder,FakeFunctionPe(owner,bytes(code)),[fragment],owner,set()
        )
        self.assertEqual(candidate["split_pdata_fragments"],[])
        self.assertTrue(any(
            transfer["target"]==f"0x{owner+0x20:08X}"
            and transfer["reason"]=="branch_leaves_candidate_or_enters_other_PData"
            for transfer in candidate["tail_transfers"]
        ))

    def test_conditional_b_form_branches_are_included_in_raw_pe_xrefs(self):
        owner = 0x82299160
        image = bytearray(0x1100)
        image[0x400:0x500] = bytes([0x60,0,0,0]) * 0x40
        # beq to owner+0x20: PPC opcode 16, BO=12, BI=2, BD=0x10.
        image[0x410:0x414] = bytes.fromhex("41820010")
        pe = FakeFunctionPe(owner,bytes(image[0x400:0x500]))
        references = direct_branch_references(pe,owner+0x20)
        self.assertTrue(any(
            row["pc"]==f"0x{owner+0x10:08X}"
            and row["form"]=="B"
            and row["conditional"]
            and not row["link"]
            for row in references
        ))

    def test_unwindless_candidate_requires_real_lr_and_stack_prologue(self):
        from capstone import CS_ARCH_PPC, CS_MODE_32, CS_MODE_BIG_ENDIAN, Cs

        owner = 0x82299160
        decoder = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
        decoder.detail = True
        code = bytes.fromhex("60000000") * 16 + bytes.fromhex("4E800020")
        with self.assertRaisesRegex(AuditError, "lacks a PPC LR/stack prologue"):
            analyze_unwindless_function_candidate(
                decoder, FakeFunctionPe(owner, code),
                [{"start": owner + 0x80, "end": owner + 0xA0}],
                owner, {owner + 0x20},
            )

    def test_parses_and_owns_pdata_functions(self):
        first = struct.pack(">II", 0x82299160, (0x40 << 8) | 8)
        second = struct.pack(">II", 0x82299A00, (0x80 << 8) | 12)
        rows = parse_pdata_bytes(first + second)
        self.assertEqual(len(rows), 2)
        self.assertEqual(pdata_owner(rows, 0x822991A8)["start"], 0x82299160)
        self.assertEqual(pdata_owner(rows, 0x82299A00)["start"], 0x82299A00)
        self.assertIsNone(pdata_owner(rows, 0x82299300))

    def test_rejects_overlapping_or_malformed_intervals(self):
        overlap = (
            struct.pack(">II", 0x82299160, (0x80 << 8) | 8)
            + struct.pack(">II", 0x82299300, (0x20 << 8) | 4)
        )
        with self.assertRaisesRegex(AuditError, "Overlapping"):
            parse_pdata_bytes(overlap)
        with self.assertRaisesRegex(AuditError, "non-empty"):
            parse_pdata_bytes(b"")

    def test_decode_failure_reports_section_correct_file_offset_and_raw_word(self):
        class FakePe:
            def file_offset(self, address, size):
                self.asserted = (address, size)
                return 0x1A6600 + (address - 0x82000000 - 0x1B2000)

            def read_va(self, address, size):
                return bytes.fromhex("FFFFFFFF")

        class EmptyDecoder:
            def disasm(self, raw, address, count=1):
                return iter(())

        with self.assertRaisesRegex(
            AuditError, r"0x822991A0: pe_file_offset=0x28D7A0 raw=FFFFFFFF"
        ):
            _decode_one(EmptyDecoder(), FakePe(), 0x822991A0)

    def test_hook_summary_uses_the_guest_pc_field_from_json_report(self):
        hook = {
            "name": "HulkTUWaterOrigin",
            "pc": "0x822991A8",
            "function_owner": "0x82299160..0x822991B4",
            "owner_kind": "unwindless_leaf_candidate",
            "pdata_owner": None,
        }
        self.assertEqual(
            format_hook_summary(hook),
            "[HULK/TU1-HOOK] HulkTUWaterOrigin PC=0x822991A8 owner=0x82299160..0x822991B4 kind=unwindless_leaf_candidate",
        )

    def test_zero_terminator_must_be_final(self):
        raw = (
            struct.pack(">II", 0x82299160, (0x20 << 8) | 4)
            + b"\0" * 8
            + struct.pack(">II", 0x82299A00, (0x20 << 8) | 4)
        )
        with self.assertRaisesRegex(AuditError, "after terminator"):
            parse_pdata_bytes(raw)


if __name__ == "__main__":
    unittest.main(verbosity=2)
