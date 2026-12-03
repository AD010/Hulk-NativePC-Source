"""Structural regressions for the original MPEG wavebank verifier."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from extend_pc_mpeg_wavebanks import frames, packet_stream


def frame(rate,channels,padded):
    sync,head,size=(0xf5,0x80,417) if rate==22050 else (0xfd,0x70,365)
    return bytes((255,sync,head|(2 if padded else 0),0xc0 if channels==1 else 0))+bytes(size+int(padded)-4)


class MpegPackets(unittest.TestCase):
    def test_each_original_family_and_alignment(self):
        for rate,channels in ((22050,1),(22050,2),(44100,2)):
            expected=[frame(rate,channels,False),frame(rate,channels,True)]
            self.assertEqual(frames(b''.join(expected)+bytes(15),2304,rate,channels),expected)

    def test_reject_bad_extent_format_and_padding(self):
        data=frame(22050,1,True)
        for raw,count,rate,ch in ((data[:-1],1152,22050,1),(data+b'\x01',1152,22050,1),
                                  (data+bytes(16),1152,22050,1),(data,2304,22050,1),
                                  (data,1152,22050,2),(data,1152,44100,2),(data,1,22050,1)):
            with self.assertRaises(ValueError):frames(raw,count,rate,ch)

    def test_packet_stream_preserves_every_frame(self):
        expected=[frame(22050,2,True),frame(22050,2,False)]
        data=packet_stream(expected);at=0
        for original in expected:
            self.assertEqual(data[at:at+4],b'\0\0\x01\xc0')
            size,=struct.unpack_from('>H',data,at+4)
            self.assertEqual(size,len(original)+3)
            self.assertEqual(data[at+6:at+9],b'\x80\0\0')
            self.assertEqual(data[at+9:at+6+size],original)
            at+=size+6
        self.assertEqual(at,len(data))


if __name__=='__main__':unittest.main()
