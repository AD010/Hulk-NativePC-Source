#!/usr/bin/env python3
"""Execute the retail PC hkFixedMemoryBlockServer/hkFreeListMemory/hkThreadMemory
constructors, TLS ownership helper, allocation/free methods and thread cache flush
in Unicorn. Only narrow Win32 TLS/critical-section API boundaries are modeled.
No PE bytes are patched on disk.
"""
from __future__ import annotations
import argparse, hashlib, json, struct
from pathlib import Path
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE, UcError
from unicorn.x86_const import *

EXPECTED_SHA = "6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233"
BASE = 0x00400000
REGION = 0x25000000
REGION_SIZE = 0x01000000
SERVER = 0x26000000
FREELIST = 0x26001000
THREAD = 0x26003000
STACK = 0x27000000
STOP = 0x27030000
STUBS = 0x28000000
TLS_INDEX = 0x3456
MASK32 = 0xffffffff

THRESHOLDS = [8,16,32,48,64,96,128,160,192,256,320,512,1024,2048,4096,8192]

def u32(b: bytes, off: int=0) -> int:
    return struct.unpack_from('<I', b, off)[0]

def p32(*xs: int) -> bytes:
    return struct.pack('<'+'I'*len(xs), *(x & MASK32 for x in xs))

def sha(b: bytes) -> str: return hashlib.sha256(b).hexdigest()

class Replay:
    def __init__(self, exe: Path):
        self.pe_bytes=exe.read_bytes()
        if sha(self.pe_bytes)!=EXPECTED_SHA:
            raise RuntimeError('original PC HULK.EXE SHA-256 mismatch')
        self.pe=pefile.PE(data=self.pe_bytes)
        if self.pe.FILE_HEADER.Machine != 0x14c or self.pe.OPTIONAL_HEADER.ImageBase != BASE:
            raise RuntimeError('expected pinned PE32/I386 image base 0x400000')
        self.image=self.pe.get_memory_mapped_image()
        self.u=Uc(UC_ARCH_X86,UC_MODE_32)
        image_size=(self.pe.OPTIONAL_HEADER.SizeOfImage+0xfff)&~0xfff
        self.u.mem_map(BASE,image_size)
        self.u.mem_write(BASE,self.image)
        self.u.mem_map(REGION,REGION_SIZE)
        self.u.mem_map(SERVER,0x10000)
        self.u.mem_map(STACK,0x20000)
        self.u.mem_map(0x29000000,0x10000)
        self.u.mem_map(STOP,0x1000)
        self.u.mem_map(STUBS,0x1000)
        self.stub_api={}
        self.tls={}
        self.tls_sets=[]
        self.tls_gets=0
        self.cs_try=0
        self.cs_leave=0
        self.cs_enter=0
        self.cs_init=0
        self.qpc_calls=0
        self.calls=[]
        self.steps=0
        self.function_hits={}
        self.traced_functions={0x6664e0:'hkFreeListMemory::batchAllocate',0x666640:'hkFreeListMemory::batchFree',0x666460:'hkFreeListMemory::singleAllocate',0x6665e0:'hkFreeListMemory::singleFree',0x66d000:'hkF