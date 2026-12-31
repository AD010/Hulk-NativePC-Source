#!/usr/bin/env python3
"""Synthetic-only regression tests for the private USA PData audit."""
import hashlib
import struct
import unittest

from audit_usa_segment_manager_targets import (
    REPORTED_LABELS,WATCHED_STARTS,UP_WATCHED_STARTS,UP_EXPECTED_BL_EDGES,
    UP_EXPECTED_NON_BL_INSTRUCTIONS,EOR_DISPUTED_ADDRESS_SPECS,
    audit,audit_xdk_entry_specs,decode_bl,
    decode_i_form_branch,direct_bl_caller_owner_evidence,
    verify_expected_bl_edges,
    verify_expected_non_bl_instructions,verify_eor_disputed_address_ownership,
    mapped_text,reconstruct_loaded_image,read_pe_u32be,mapped_sections,owner,parse_embedded_pdata,parse_pdata,scan_bl,
)

BASE=0x82000000
TEXT_RVA=0x1000
PDATA_RVA=0x2000


def pe_fixture():
    image=bytearray(0x3000)
    image[:2]=b"MZ"
    struct.pack_into("<I",image,0x3c,0x80)
    pe=0x80
    image[pe:pe+4]=b"PE\0\0"
    coff=pe+4
    struct.pack_into("<HHIIIHH",image,coff,0x01F2,3,0,0,0,0xE0,0x102)
    opt=coff+20
    struct.pack_into("<H",image,opt,0x10b)
    struct.pack_into("<I",image,opt+28,BASE)
    struct.pack_into("<I",image,opt+56,len(image))
    struct.pack_into("<I",image,opt+60,0x400)
    sec=opt+0xE0
    image[sec:sec+8]=b".text\0\0\0"
    TEXT_RAW=0x400
    PDATA_RAW=0x800
    struct.pack_into("<IIII",image,sec+8,0x100,TEXT_RVA,0x100,TEXT_RAW)
    sec+=40
    image[sec:sec+8]=b".pdata\0\0"
    struct.pack_into("<IIII",image,sec+8,0x80,PDATA_RVA,0x80,PDATA_RAW)
    sec+=40
    image[sec:sec+8]=b".data\0\0\0"
    DATA_RVA,DATA_RAW=0x2800,0x900
    struct.pack_into("<IIII",image,sec+8,0x100,DATA_RVA,0x100,DATA_RAW)

    pc=BASE+TEXT_RVA
    # The authenticated XEX restore is a decrypted PE file image. Put
    # deliberately different filler at the RVAs and real bytes at raw pointers.
    image[TEXT_RVA:TEXT_RVA+0x100]=bytes([0xA5])*0x100
    image[PDATA_RVA:PDATA_RVA+0x80]=bytes([0x5A])*0x80
    image[DATA_RVA:DATA_RVA+0x100]=bytes([0xCC])*0x100
    image[DATA_RAW:DATA_RAW+0x100]=bytes(0x100)
    struct.pack_into(">I",image,DATA_RAW,0xBF800000)
    struct.pack_into(">I",image,TEXT_RAW,(18<<26)|0x20|1)
    struct.pack_into(">I",image,TEXT_RAW+0x20,0x4E800020)
    struct.pack_into(">II",image,PDATA_RAW,pc+0x20,0x40000403)
    struct.pack_into(">II",image,PDATA_RAW+8,pc+0x40,0x40000404)
    return bytes(image)


P_DATA=("address,end,prolog_words,flags,classification\n"
        f"{BASE+TEXT_RVA+0x20},{BASE+TEXT_RVA+0x30},3,1,ordinary\n"
        f"{BASE+TEXT_RVA+0x40},{BASE+TEXT_RVA+0x50},4,1,ordinary\n").encode()


class SegmentManagerPdataAuditTests(unittest.TestCase):
    def test_pe_file_text_uses_pointer_to_raw_data_not_rva(self):
        base,size,text,va=mapped_text(pe_fixture())
        self.assertEqual((base,size,va),(BASE,0x3000,BASE+TEXT_RVA))
        self.assertEqual(len(text),0x100)
        self.assertEqual(struct.unpack_from(">I",text,0)[0],(18<<26)|0x20|1)
        self.assertEqual(struct.unpack_from(">I",text,0x20)[0],0x4E800020)
        self.assertEqual(text[0x40:0x44],bytes(4))

    def test_restored_pe_file_image_is_not_reconstructed_or_remapped(self):
        source=pe_fixture()
        base,mapped,mapped_sha=reconstruct_loaded_image(source)
        self.assertEqual(base,BASE)
        self.assertIs(mapped,source)
        self.assertEqual(mapped_sha,hashlib.sha256(source).hexdigest())
        self.assertEqual(mapped[TEXT_RVA:TEXT_RVA+0x100],bytes([0xA5])*0x100)
        self.assertEqual(mapped[PDATA_RVA:PDATA_RVA+0x80],bytes([0x5A])*0x80)
        self.assertEqual(struct.unpack_from(">I",mapped,0x400)[0],(18<<26)|0x20|1)
        self.assertEqual(struct.unpack_from(">I",mapped,0x420)[0],0x4E800020)
        self.assertEqual(struct.unpack_from(">II",mapped,0x800),(BASE+TEXT_RVA+0x20,0x40000403))

    def test_pe_word_reader_uses_section_raw_pointer_and_be_order(self):
        image=pe_fixture()
        base,size,sections=mapped_sections(image)
        self.assertEqual(read_pe_u32be(image,base,sections,BASE+TEXT_RVA),
                         (18<<26)|0x20|1)
        self.assertEqual(read_pe_u32be(image,base,sections,BASE+0x2800),0xBF800000)
        with self.assertRaisesRegex(ValueError,"outside file-backed sections"):
            read_pe_u32be(image,base,sections,BASE+0x2A00)

    def test_loaded_pe_image_rejects_overlapping_virtual_sections(self):
        image=bytearray(pe_fixture())
        second=0x80+4+20+0xE0+40
        struct.pack_into("<I",image,second+12,TEXT_RVA+0x80)
        with self.assertRaisesRegex(ValueError,"overlapping PE virtual sections"):
            reconstruct_loaded_image(bytes(image))

    def test_embedded_pdata_decode_and_csv_parity(self):
        rows,va,raw,used=parse_embedded_pdata(pe_fixture())
        self.assertEqual(va,BASE+PDATA_RVA)
        self.assertEqual(used,16)
        self.assertEqual(rows,parse_pdata(P_DATA))

    def test_pdata_half_open_intervals(self):
        rows,_,_,_=parse_embedded_pdata(pe_fixture())
        self.assertIsNone(owner(rows,BASE+TEXT_RVA+0x1c))
        self.assertEqual(owner(rows,BASE+TEXT_RVA+0x24)["address"],BASE+TEXT_RVA+0x20)
        self.assertIsNone(owner(rows,BASE+TEXT_RVA+0x30))

    def test_branch_with_link_and_caller_scan(self):
        image=pe_fixture()
        _,_,text,va=mapped_text(image)
        word=struct.unpack_from(">I",text,0)[0]
        self.assertEqual(decode_bl(word,va),va+0x20)
        self.assertEqual(scan_bl(text,va,[va+0x20])[va+0x20],[va])

    def test_overlap_and_malformed_csv_fail_closed(self):
        bad=("address,end,prolog_words,flags,classification\n"
             f"{BASE+0x1000},{BASE+0x1020},3,1,ordinary\n"
             f"{BASE+0x101c},{BASE+0x1030},3,1,ordinary\n").encode()
        with self.assertRaisesRegex(ValueError,"overlapping"):
            parse_pdata(bad)
        bad2=("address,end,prolog_words,flags,classification\n"
              f"{BASE+0x1001},{BASE+0x1020},3,1,ordinary\n").encode()
        with self.assertRaisesRegex(ValueError,"invalid"):
            parse_pdata(bad2)

    def test_external_csv_must_match_embedded_table(self):
        image=pe_fixture()
        bad=P_DATA.replace(b"ordinary",b"special_helper",1)
        with self.assertRaisesRegex(ValueError,"differs from embedded"):
            audit(image,bad,hashlib.sha256(image).hexdigest(),
                  hashlib.sha256(bad).hexdigest())

    def test_synthetic_report_keeps_scope_explicit(self):
        image=pe_fixture()
        result=audit(image,P_DATA,hashlib.sha256(image).hexdigest(),
                     hashlib.sha256(P_DATA).hexdigest())
        self.assertEqual(result["schema"],"hulk_usa_segment_manager_pdata_audit_v3")
        self.assertEqual(result["pdata_function_count"],2)
        self.assertTrue(any("function-boundary metadata" in x for x in result["scope"]))
        self.assertEqual(result["pdata_source"],"decrypted PE file-image .pdata + SHA-pinned external CSV parity")
        self.assertIsNone(result["cylinder_finish_global_initial_bits"])
        self.assertEqual(result["cylinder_finish_global_va"],"0x82E28F90")

    def test_embedded_only_report_works_without_external_pdata(self):
        image=pe_fixture()
        result=audit(image,None,hashlib.sha256(image).hexdigest(),None)
        self.assertEqual(result["pdata_source"],"decrypted PE file-image .pdata")
        self.assertEqual(result["pdata_function_count"],2)
        self.assertIsNone(result["pdata_csv_sha256"])
        self.assertEqual(result["cylinder_finish_global_initial_bits"],None)

    def test_xdk_entry_kind_and_direct_caller_are_instruction_verified(self):
        base=BASE+TEXT_RVA
        rows=[
            {"address":base,"end":base+0x10,"prolog_words":4,"flags":1,"classification":"ordinary"},
            {"address":base+0x20,"end":base+0x30,"prolog_words":3,"flags":1,"classification":"ordinary"},
        ]
        text=bytearray(0x100)
        struct.pack_into(">I",text,0,(18<<26)|0x20|1)
        spec={"address":base+0x20,"kind":3,"kind_name":"EndVertices",
              "direct_callers":((base+4,base),)}
        result=audit_xdk_entry_specs(rows,bytes(text),base,(spec,))
        self.assertEqual(result[0]["kind_name"],"EndVertices")
        self.assertTrue(result[0]["all_direct_callers_verified"])
        self.assertEqual(result[0]["direct_bl_callers"][0]["decoded_target"],f"0x{base+0x20:08X}")
        self.assertEqual(result[0]["direct_bl_callers"][0]["caller_pdata_owner"],f"0x{base:08X}..0x{base+0x10:08X}")

    def test_xdk_caller_owner_mismatch_fails_closed(self):
        base=BASE+TEXT_RVA
        rows=[{"address":base,"end":base+0x10,"prolog_words":4,"flags":1,"classification":"ordinary"}]
        text=bytearray(0x100)
        struct.pack_into(">I",text,0,(18<<26)|0x20|1)
        spec={"address":base+0x20,"kind":0,"kind_name":"DrawVertices",
              "direct_callers":((base+4,base+4),)}
        result=audit_xdk_entry_specs(rows,bytes(text),base,(spec,))
        self.assertFalse(result[0]["all_direct_callers_verified"])
        self.assertFalse(result[0]["direct_bl_callers"][0]["verified"])

    def test_draw_vertices_up_kind_is_not_alias_of_end_vertices(self):
        image=pe_fixture()
        report=audit(image,None,hashlib.sha256(image).hexdigest(),None)
        coverage=report["xdk_kind_coverage"]
        self.assertEqual(coverage["enum"]["2"],"DrawVerticesUP")
        self.assertEqual(coverage["enum"]["3"],"EndVertices")
        self.assertEqual(coverage["enum"]["4"],"DrawIndexedVerticesUP")
        self.assertEqual(coverage["candidate_direct_bl_entry_kinds"],[0,1,3])
        self.assertEqual(coverage["observed_verified_candidate_kinds"],[])
        self.assertEqual(coverage["not_yet_source_admitted_kinds"],[0,1,2,3,4])
        entries={x["kind_name"]:x for x in report["candidate_xdk_entry_graph"]}
        self.assertEqual(entries["EndVertices"]["address"],"0x8288D8F8")
        self.assertNotIn("DrawVerticesUP",entries)

    def test_non_link_trampoline_decodes_to_real_pdata_owner(self):
        pc=BASE+TEXT_RVA+0x80
        target=pc+0x1F28
        word=(18<<26)|(0x1F28&0x03FFFFFC)
        self.assertEqual(decode_i_form_branch(word,pc),(target,False))
        self.assertIsNone(decode_bl(word,pc))

    def test_up_conflict_address_is_interior_not_pdata_entry(self):
        self.assertIn(0x82891E28,REPORTED_LABELS)
        self.assertIn(0x82891C38,UP_WATCHED_STARTS)
        base=BASE+TEXT_RVA
        rows=[{"address":0x82891C38,"end":0x82891ED4,
               "prolog_words":4,"flags":1,"classification":"ordinary"}]
        self.assertEqual(owner(rows,0x82891E28)["address"],0x82891C38)
        self.assertIsNone(owner(rows,0x82891C38-4))

    def test_segment_manager_hash_insert_owner_is_watched(self):
        self.assertIn(0x824D76C8,WATCHED_STARTS)
        self.assertIn(0x824D57A0,REPORTED_LABELS)

    def test_direct_bl_callers_are_grouped_by_pdata_owner(self):
        base=BASE+TEXT_RVA
        rows=[
            {"address":base,"end":base+0x20,"prolog_words":4,"flags":1,"classification":"ordinary"},
            {"address":base+0x20,"end":base+0x40,"prolog_words":4,"flags":1,"classification":"ordinary"},
        ]
        result=direct_bl_caller_owner_evidence(rows,[base+4,base+8,base+0x24])
        self.assertEqual([x["caller_owner"] for x in result],[
            f"0x{base:08X}..0x{base+0x20:08X}",
            f"0x{base:08X}..0x{base+0x20:08X}",
            f"0x{base+0x20:08X}..0x{base+0x40:08X}",
        ])

    def test_expected_up_helper_bl_edges_are_exact_and_fail_closed(self):
        base=BASE+TEXT_RVA
        rows=[{"address":base+0x20,"end":base+0x50,
               "prolog_words":3,"flags":1,"classification":"ordinary"}]
        text=bytearray(0x100)
        pc=base+0x24
        target=base+0x80
        word=(18<<26)|((target-pc)&0x03FFFFFC)|1
        struct.pack_into(">I",text,0x24,word)
        expected=((base+0x20,pc,target),)
        good=verify_expected_bl_edges(rows,bytes(text),base,expected)
        self.assertTrue(good[0]["verified"])
        self.assertEqual(good[0]["decoded_target"],f"0x{target:08X}")

        bad=verify_expected_bl_edges(rows,bytes(text),base,
                                     ((base+0x20,pc,target+4),))
        self.assertFalse(bad[0]["verified"])

    def test_cp283_disputed_addresses_are_explicitly_audited(self):
        self.assertTrue({
            0x824D5790,0x824D5798,0x824D57A0,
            0x824D6160,0x824D6168,0x824D76C8,
        }.issubset(set(REPORTED_LABELS)))
        base=BASE+TEXT_RVA
        rows=[
            {"address":base+0x80,"end":base+0x98,"prolog_words":0,"flags":1,"classification":"ordinary"},
            {"address":base+0xC0,"end":base+0x120,"prolog_words":5,"flags":1,"classification":"ordinary"},
            {"address":base+0x140,"end":base+0x1C0,"prolog_words":3,"flags":1,"classification":"ordinary"},
        ]
        self.assertEqual(owner(rows,base+0x90)["address"],base+0x80)
        self.assertIsNone(owner(rows,base+0x98))
        self.assertEqual(owner(rows,base+0xD0)["address"],base+0xC0)
        self.assertEqual(owner(rows,base+0x150)["address"],base+0x140)


    def test_authenticated_up_helper_instruction_map_has_one_exact_bl_and_three_non_bl_sites(self):
        self.assertEqual(UP_EXPECTED_BL_EDGES,(
            (0x8288DE90,0x8288DE90,0x82891E28,0x82891C38),
        ))
        self.assertEqual(UP_EXPECTED_NON_BL_INSTRUCTIONS,(
            (0x8288DE90,0x8288DED4,0x38FE0014,"addi r7,r30,0x14"),
            (0x8288DE90,0x8288DEF0,0x390B0200,"addi r8,r11,0x200"),
            (0x8288DE90,0x8288DF1C,0x3B000013,"li r24,0x13"),
        ))

    def test_expected_up_bl_edge_matches_source_bytes_and_exact_destination_owner(self):
        callsite=0x8288DE90
        target=0x82891E28
        text_va=callsite
        text=bytearray(0x100)
        displacement=target-callsite
        self.assertEqual(displacement&3,0)
        self.assertGreaterEqual(displacement,-0x02000000)
        self.assertLess(displacement,0x02000000)
        word=(18<<26)|(displacement&0x03FFFFFC)|1
        struct.pack_into(">I",text,0,word)
        rows=[
            {"address":callsite,"end":0x8288DF30,"prolog_words":3,
             "flags":1,"classification":"ordinary"},
            {"address":0x82891C38,"end":0x82891ED4,"prolog_words":4,
             "flags":1,"classification":"ordinary"},
        ]
        rows.sort(key=lambda row: row["address"])
        verified=verify_expected_bl_edges(rows,bytes(text),text_va)
        self.assertEqual(len(verified),1)
        self.assertTrue(verified[0]["verified"])
        self.assertEqual(verified[0]["decoded_target"],"0x82891E28")
        self.assertEqual(verified[0]["target_pdata_owner"],"0x82891C38..0x82891ED4")
        mutated=bytearray(text)
        struct.pack_into(">I",mutated,0,0x7C0802A6)
        rejected=verify_expected_bl_edges(rows,bytes(mutated),text_va)
        self.assertFalse(rejected[0]["verified"])

    def test_expected_up_bl_rejects_wrong_destination_pdata_owner(self):
        callsite=0x8288DE90
        target=0x82891E28
        text_va=callsite-0x20
        text=bytearray(0x2000)
        word=(18<<26)|((target-callsite)&0x03FFFFFC)|1
        struct.pack_into(">I",text,0x20,word)
        rows=[
            {"address":callsite,"end":0x8288DF30,"prolog_words":3,
             "flags":1,"classification":"ordinary"},
            {"address":0x82891C38,"end":0x82891ED4,"prolog_words":4,
             "flags":1,"classification":"ordinary"},
        ]
        bad=verify_expected_bl_edges(
            rows,bytes(text),text_va,((callsite,callsite,target,0x82891C40),))
        self.assertFalse(bad[0]["verified"])
        self.assertEqual(bad[0]["target_pdata_owner"],"0x82891C38..0x82891ED4")

    def test_expected_up_helper_non_bl_instructions_are_exact_and_fail_closed(self):
        base=BASE+TEXT_RVA
        owner_start=base+0x20
        rows=[{"address":owner_start,"end":owner_start+0x40,
               "prolog_words":3,"flags":1,"classification":"ordinary"}]
        text=bytearray(0x100)
        expected=(
            (owner_start,base+0x24,0x38FE0014,"addi r7,r30,0x14"),
            (owner_start,base+0x28,0x390B0200,"addi r8,r11,0x200"),
            (owner_start,base+0x2c,0x3B000013,"li r24,0x13"),
        )
        for _,pc,word,_ in expected:
            struct.pack_into(">I",text,pc-base,word)
        good=verify_expected_non_bl_instructions(rows,bytes(text),base,expected)
        self.assertEqual(len(good),3)
        self.assertTrue(all(item["verified"] for item in good))
        self.assertTrue(all(item["decoded_direct_branch_target"] is None for item in good))

        changed=bytearray(text)
        struct.pack_into(">I",changed,0x28,0x48000001)
        bad=verify_expected_non_bl_instructions(rows,bytes(changed),base,expected)
        self.assertFalse(bad[1]["verified"])
        self.assertNotEqual(bad[1]["instruction_word"],bad[1]["expected_instruction_word"])

    def test_disputed_eor_addresses_are_audited_without_semantic_roles(self):
        self.assertEqual(len(EOR_DISPUTED_ADDRESS_SPECS),15)
        by_address={item[0]:item for item in EOR_DISPUTED_ADDRESS_SPECS}
        self.assertEqual(by_address[0x824D5798][1],0x4E800020)  # blr
        self.assertEqual(by_address[0x824D4598][1],0x91230008)  # stw r9,8(r3)
        self.assertEqual(by_address[0x824D4900][2:],
                         (0x824D48D0,0x824D4934))
        self.assertEqual(by_address[0x824D6168][2:],
                         (0x824D6140,0x824D61A0))

    def test_disputed_address_audit_checks_bytes_and_pdata_owner(self):
        base=BASE+TEXT_RVA
        text=bytearray(0x100)
        address=base+0x20
        struct.pack_into(">I",text,0x20,0x4E800020)
        rows=[{"address":address-0x10,"end":address+0x10,
               "prolog_words":0,"flags":1,"classification":"ordinary"}]
        spec=((address,0x4E800020,address-0x10,address+0x10),)
        result=verify_eor_disputed_address_ownership(rows,bytes(text),base,spec)
        self.assertTrue(result["all_observations_complete"])
        self.assertEqual(result["semantic_role_assignment"],"none")
        self.assertEqual(result["addresses"][0]["pdata_owner"],
                         f"0x{address-0x10:08X}..0x{address+0x10:08X}")
        self.assertTrue(result["addresses"][0]["instruction_readable"])
        self.assertTrue(result["addresses"][0]["pdata_lookup_complete"])
        self.assertTrue(result["addresses"][0]["matches_historical_expectation"])
        self.assertEqual(result["historical_match_count"],1)

        # Different source bytes or historical owner guesses remain visible
        # without being misreported as an incomplete read of the PE file image.
        changed=bytearray(text)
        struct.pack_into(">I",changed,0x20,0x7D8802A6)
        different_word=verify_eor_disputed_address_ownership(
            rows,bytes(changed),base,spec)
        self.assertTrue(different_word["all_observations_complete"])
        self.assertFalse(different_word["addresses"][0]["instruction_matches"])
        self.assertFalse(different_word["addresses"][0]["matches_historical_expectation"])

        different_owner=verify_eor_disputed_address_ownership(
            rows,bytes(text),base,((address,0x4E800020,address-8,address+0x10),))
        self.assertTrue(different_owner["all_observations_complete"])
        self.assertFalse(different_owner["addresses"][0]["owner_matches"])
        self.assertFalse(different_owner["addresses"][0]["matches_historical_expectation"])

        unreadable=verify_eor_disputed_address_ownership(
            rows,bytes(text),base,((base+len(text)+4,0x4E800020,None,None),))
        self.assertFalse(unreadable["all_observations_complete"])
        self.assertIsNone(unreadable["addresses"][0]["instruction_word"])


if __name__=="__main__": unittest.main(verbosity=2)
