"""Reject invalid player project aliases and bank envelopes before use."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from player_audio_crosswalk import crc, fev_alias, label, wave_alias


class PlayerAudioCrosswalk(unittest.TestCase):
    def setUp(self):
        self.src=label(6);self.dst=label(5)
        self.fev=(b'\x01'+self.src+b'\0'+struct.pack('>I',crc(self.src))+b'FEV1\0\0,\0'+
                  b'\0'.join([self.src]*5)+b'\0')
        self.sb=self.src+b'_preloadsamples_1';self.db=self.dst+b'_preloadsamples_1'
        self.fsb=b'FSB3'+struct.pack('<5I',1,88,4,0x30001,0)+bytes(88)+b'abcd'
        self.wave=self.sb+b'.fsb\0'+struct.pack('>II',crc(self.sb),1)+self.fsb

    def test_fev_only_names_and_outer_owner(self):
        expected=(b'\x01'+self.dst+b'\0'+struct.pack('<I',crc(self.dst))+b'FEV1\0\0,\0'+
                  b'\0'.join([self.dst]*5)+b'\0')
        self.assertEqual(fev_alias(self.fev,self.src,self.dst),expected)

    def test_fsb_inner_bytes_preserved(self):
        self.assertEqual(wave_alias(self.wave,self.sb,self.db,1),
                         self.db+b'.fsb\0'+struct.pack('<II',crc(self.db),1)+self.fsb)

    def test_reject_wrong_owner_or_alias_collision(self):
        for raw in (self.fev.replace(struct.pack('>I',crc(self.src)),bytes(4),1),
                    self.fev+self.dst):
            with self.assertRaises(ValueError):fev_alias(raw,self.src,self.dst)
        with self.assertRaises(ValueError):fev_alias(self.fev,self.src,self.src)

    def test_reject_wrong_bank_count_or_extent(self):
        with self.assertRaises(ValueError):wave_alias(self.wave,self.sb,self.db,2)
        with self.assertRaises(ValueError):wave_alias(self.wave[:-1],self.sb,self.db,1)
        with self.assertRaises(ValueError):wave_alias(self.wave,self.db,self.sb,1)


if __name__=='__main__':unittest.main()
