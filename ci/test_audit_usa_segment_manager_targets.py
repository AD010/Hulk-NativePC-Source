#!/usr/bin/env python3
"""Synthetic-only regression tests for the private USA PData audit."""
import hashlib
import struct
import unittest

from audit_usa_segment_manager_targets import (
    audit,decode_bl,mapped_text,owner,parse_pdata,scan_bl,
)

BASE=0x82000000
TEXT_RVA=0x1000

def pe_fixture():
    image=bytearray(0x3000)
    image[:2]=b"MZ"
    struct.pack_into("<I",image,0x3c,0x80)
    pe=0x80
    image[pe:pe+4]=b"PE\0\0"
    coff=pe+4
    struct.pack_into("<HHIIIHH",image,coff,0x01F2,1,0,0,0,0xE0,0x102)
    opt=coff+20
    struct.pack_into("<H",image,opt,0x10b)
    struct.pack_into("<I",image,opt+28,BASE)
    struct.pack_into("<I",image,opt+56,len(image))
    struct.pack_into("<I",image,opt+60,0x400)
    sec=opt+0xE0
    image[sec:sec+8]=b".text\0\0\0"
    struct.pack_into("<IIII",image,sec+8,0x100,TEXT_RVA,0x100,0x400)
    pc=BASE+TEXT_RVA
    struct.pack_into(">I",image,TEXT_RVA,(18<<26)|0x20|1)
    struct.pack_into(">I",image,TEXT_RVA+0x20,0x4E800020)
    return bytes(image)

P_DATA=("address,end,prolog_words,flags,classification\n"
        f"{BASE+TEXT_RVA+0x10},{BASE+TEXT_RVA+0x30},3,1,ordinary\n"
        f"{BASE+TEXT_RVA+0x40},{BASE+TEXT_RVA+0x50},4,1,ordinary\n").encode()

class SegmentManagerPdataAuditTests(unittest.TestCase):
    def test_mapped_pe_text(self):
        base,size,text,va=mapped_text(pe_fixture())
        self.assertEqual((base,size,va),(BASE,0x3000,BASE+TEXT_RVA))
        self.assertEqual(struct.unpack_from(">I",text,0x20)[0],0x4E800020)

    def test_pdata_half_open_intervals(self):
        rows=parse_pdata(P_DATA)
        self.assertIsNone(owner(rows,BASE+TEXT_RVA+0x0c))
        self.assertEqual(owner(rows,BASE+TEXT_RVA+0x20)["address"],BASE+TEXT_RVA+0x10)
        self.assertIsNone(owner(rows,BASE+TEXT_RVA+0x30))

    def test_branch_with_link_and_caller_scan(self):
        image=pe_fixture()
        _,_,text,va=mapped_text(image)
        word=struct.unpack_from(">I",text,0)[0]
        self.assertEqual(decode_bl(word,va),va+0x20)
        self.assertEqual(scan_bl(text,va,[va+0x20])[va+0x20],[va])

    def test_overlap_and_bad_intervals_fail_closed(self):
        bad=("address,end,prolog_words,flags,classification\n"
             f"{BASE+0x1000},{BASE+0x1020},3,1,ordinary\n"
             f"{BASE+0x101c},{BASE+0x1030},3,1,ordinary\n").encode()
        with self.assertRaisesRegex(ValueError,"overlapping"):
            parse_pdata(bad)
        bad2=("address,end,prolog_words,flags,classification\n"
              f"{BASE+0x1001},{BASE+0x1020},3,1,ordinary\n").encode()
        with self.assertRaisesRegex(ValueError,"invalid"):
            parse_pdata(bad2)

    def test_synthetic_report_keeps_scope_explicit(self):
        image=pe_fixture()
        result=audit(image,P_DATA,hashlib.sha256(image).hexdigest(),
                     hashlib.sha256(P_DATA).hexdigest())
        self.assertEqual(result["schema"],"hulk_usa_segment_manager_pdata_audit_v1")
        self.assertEqual(result["pdata_function_count"],2)
        self.assertTrue(any("direct BL callsites only" in x for x in result["scope"]))

if __name__=="__main__": unittest.main(verbosity=2)
