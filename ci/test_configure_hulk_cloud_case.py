import unittest
# The canonical manual Release preflight executes this module. Import the
# source-family TestCase so the new archive guard is not an orphan test.
from test_verify_hulk_usa_gameplay_family import UsaGameplayFamilyTest
from configure_hulk_cloud_case import CLOUD_CASES, configure, count_matching_frames, phase_evidence
from pathlib import Path
import struct
import tempfile
import tomllib

BASE='game_data_root = ""\nwindow_width = 0\nwindow_height = 0\nfullscreen = true\nhulk_eor_vulkan_replay = true\n'

class CloudCaseTest(unittest.TestCase):
    def test_ordered_native_viewports(self):
        self.assertEqual([(c["width"], c["height"]) for c in CLOUD_CASES],
                         [(1280,720),(2560,1440),(1280,800),(2560,1600)])
        self.assertEqual(len({c["id"] for c in CLOUD_CASES}),4)
        self.assertTrue(all(c["samples"] >= 12 for c in CLOUD_CASES))
        self.assertFalse(CLOUD_CASES[0]["missing_intro"])
        self.assertTrue(all(c["missing_intro"] for c in CLOUD_CASES[1:]))
        self.assertEqual(CLOUD_CASES[-1]["id"],"native-16x10-full")
    def test_two_aspects_and_newlines(self):
        for sep in ("\n", "\r\n"):
            for case in CLOUD_CASES:
                w,h=case['width'],case['height']
                out=configure(BASE.replace("\n",sep),r'C:\Temp\Hulk "USA"',w,h)
                values=tomllib.loads(out)
                self.assertEqual(values,{"game_data_root":'C:/Temp/Hulk "USA"',"window_width":w,"window_height":h,"fullscreen":False,"hulk_eor_vulkan_replay":True})
    def test_signal_migration_is_explicit_and_isolated(self):
        for base in (BASE, BASE + "hulk_eor_signal_witness = false\n"):
            normal = tomllib.loads(configure(base,"C:/Test",1280,720))
            diagnostic = tomllib.loads(configure(base,"C:/Test",1280,720,signal_migration=True))
            self.assertEqual(diagnostic, {**normal, "hulk_eor_signal_witness": True})
        with self.assertRaises(ValueError):
            configure(BASE + "hulk_eor_signal_witness = true\n","C:/Test",1280,720,signal_migration=True)
    def test_reject_invalid_config(self):
        for base,w,h in ((BASE,640,360),(BASE,640,400),(BASE,720,480),(BASE.replace("window_width = 0","window_width = 1280"),1280,800),(BASE.replace("fullscreen = true","fullscreen = false"),1280,720),(BASE+'window_width = 0\n',1280,720)):
            with self.assertRaises(ValueError):
                configure(base,"C:/Test",w,h)

    def test_native_capture_extent_and_complete_file(self):
        def bmp(w,h):
            pixels=w*h*4
            header=bytearray(54)
            struct.pack_into("<2sI",header,0,b"BM",54+pixels)
            struct.pack_into("<IIiiHHII",header,10,54,40,w,-h,1,32,0,pixels)
            return bytes(header)+bytes(pixels)
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            (root/"eor-source-0.bmp").write_bytes(bmp(1280,720))
            (root/"eor-source-1.bmp").write_bytes(bmp(640,360))
            (root/"eor-source-2.bmp").write_bytes(bmp(1280,720)[:-1])
            (root/"eor-source-3.bmp").write_bytes(b"BM")
            (root/"frame-00.bmp").write_bytes(bmp(1280,720))
            self.assertEqual(count_matching_frames(root,1280,720),1)
            self.assertEqual(count_matching_frames(root,640,360),1)
            self.assertEqual(count_matching_frames(root,1280,800),0)
            self.assertEqual(count_matching_frames(root,1280,720,True),0)
            flat = bytearray(bmp(1280,720))
            flat[54:] = bytes((80,80,80,255))*(1280*720)
            (root/"eor-source-4.bmp").write_bytes(flat)
            self.assertEqual(count_matching_frames(root,1280,720,True),0)
            varied = bytearray(bmp(1280,720))
            for y in range(720):
                varied[54+y*1280*4:54+(y+1)*1280*4] = bytes(
                    (y%256, (y//3)%256, 90, 255))*1280
            (root/"eor-source-5.bmp").write_bytes(varied)
            self.assertEqual(count_matching_frames(root,1280,720,True),1)
            self.assertEqual(count_matching_frames(root,1280,720),3)

    def test_phase_evidence_cannot_pass_intro_or_duplicate_frames(self):
        w,h=96,96
        def bmp(seed):
            pixels=w*h*4
            header=bytearray(54)
            struct.pack_into("<2sI",header,0,b"BM",54+pixels)
            struct.pack_into("<IIiiHHII",header,10,54,40,w,-h,1,32,0,pixels)
            return bytes(header)+bytes(v for y in range(h) for x in range(w)
                for v in ((x*3+seed)%256,(y*5+seed)%256,90,255))
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            for name,seed in (("intro-1-0-0",0),("menu-2-0-0",10),
                              ("menu-3-4-1",15),("menu-4-4-1",15),
                              ("play-5-5-2",20),("play-6-5-2",80),
                              ("resume-7-2-4",10),("move-8-5-2",20),
                              ("move-9-5-2",100),("eor-source-9",20)):
                (root/("eor-source-"+name+".bmp")).write_bytes(bmp(seed))
            evidence=phase_evidence(root,w,h)
            self.assertEqual(evidence["intro"]["perspective"],0)
            self.assertEqual(evidence["menu"]["visible"],3)
            self.assertEqual(evidence["menu"]["perspective"],2)
            self.assertEqual(evidence["menu"]["distinct_3d"],1)
            self.assertEqual(evidence["play"]["distinct_archive_3d"],2)
            self.assertEqual(evidence["resume"]["visible"],0)
            self.assertEqual(evidence["move"]["distinct_archive_3d"],2)
            self.assertEqual(evidence["move"]["new_archive_grids"],1)

if __name__ == "__main__":
    unittest.main()
