"""Synthetic coverage for private bank staging; no original game bytes."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from stage_sm3_runtime_bank import parse_abi, validate_programs, members, check_native

def fixture():
    rows=[];pairs=[];payloads={}
    for i in range(2597):
        for stage,variant in ((1,0),(2,1),(2,2)):
            source=hashlib.sha256(struct.pack("<II",i,stage)).digest()
            data=struct.pack("<III",0xfffe0300 if stage==1 else 0xffff0300,0,65535)
            name=source.hex()+(".vs_3_0.bin" if stage==1 else f".alpha{variant-1}.ps_3_0.bin")
            payloads[name]=data
            rows.append(source+hashlib.sha256(data).digest()+struct.pack("<4I",stage,variant,0,0))
        pairs.append(struct.pack("<5I",i+1,0,3*i,3*i+1,3*i+2))
    abi=b"HSM3ABI1"+struct.pack("<4I",1,len(rows),len(pairs),0)+b"".join(rows)+b"".join(pairs)
    return abi,payloads

class BankTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.abi,cls.payloads=fixture()
        cls.programs,cls.passes=parse_abi(cls.abi)

    def test_full_program_set(self):
        self.assertEqual((len(self.programs),len(self.passes)),(7791,2597))
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"native.zip"
            with zipfile.ZipFile(path,"w") as z:
                for k,v in self.payloads.items():
                    z.writestr("programs/"+k,v)
            with zipfile.ZipFile(path) as z:
                validate_programs(z,self.programs)

    def test_missing_and_wrong_program(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"native.zip"
            for mode in ("missing","wrong"):
                with zipfile.ZipFile(path,"w") as z:
                    for i,(k,v) in enumerate(self.payloads.items()):
                        if i==0 and mode=="missing":
                            continue
                        z.writestr("programs/"+k,b"bad!" if i==0 and mode=="wrong" else v)
                with zipfile.ZipFile(path) as z:
                    with self.assertRaises(ValueError):
                        validate_programs(z,self.programs)

    def test_unsafe_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"native.zip"
            for invalid in ("../outside","programs/../outside","C:/outside"):
                with zipfile.ZipFile(path,"w") as z:
                    z.writestr(invalid,b"")
                with zipfile.ZipFile(path) as z:
                    with self.assertRaises(ValueError):
                        members(z)

    def test_abi_ownership_and_native_profile(self):
        wrong=bytearray(self.abi)
        at=24+80*7791
        struct.pack_into("<I",wrong,at+12,0)
        with self.assertRaises(ValueError):
            parse_abi(wrong)
        with self.assertRaises(ValueError):
            check_native(struct.pack("<III",0xffff0300,0,65535),1)

if __name__=="__main__":
    unittest.main()
