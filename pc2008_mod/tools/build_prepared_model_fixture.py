#!/usr/bin/env python3
"""Build a private test fixture from an authenticated staged model archive."""
import argparse
import hashlib
from pathlib import Path
import struct
import sys

PINS = {
    'ae17c6e427a7618692154d5ff01fbe70ce1867af926b1956d6088a25de5059a4': (697,2806),
    '00ad4236012d539ac34c9b30645b45e8b9a0b673e91e061c1360c4117a70eab3': (750,3043),
    'c5df62109162fc51157156c0c353ba8d13d2ed53ef0b6deb21d82be88ffca25c': (774,3120),
    '535c109ad0fd9378a109becda0ce37c729a8c411adbcb55cfde2315f8aea5095': (780,3143),
    '0afc388a25fd21f53cfa8badb1bae3e72a94ab7becd4fe344052fc3885b6a202': (782,3146),
    '0390ae3231eb7318e7111096a4727565d47315b1b2b6bc311b6916b6fc58fc1d': (804,3265),
    'efcc508954b7c9a4f915053d96ccf3ff64eb40c48e299e5bea3a26f3c8297e47': (810,3280),
}

def need(ok,why):
    if not ok:raise ValueError(why)
def sha(b):return hashlib.sha256(b).hexdigest()
def read(path,pin):
    b=Path(path).read_bytes();need(sha(b)==pin,'input identity '+str(path));return b

def build(a):
    helper=Path(a.helper).resolve();read(helper,'d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f');sys.path.insert(0,str(helper.parent))
    import reproduce_181 as r
    bank=Path(a.owners).read_bytes();pin=sha(bank);need(pin in PINS,'owner generation');n,m=PINS[pin]
    need(len(bank)==24+76*n+56*m and bank[:24]==struct.pack('<8s4I',b'HSM3AOW1',1,n,m,0),'owner extent')
    idx=r.groups(read(a.index,a.index_sha),'<');raw=read(a.models,a.models_sha);rows=idx['Models'];r.pcfooter(raw,rows)
    out=bytearray();last=0
    for i in range(n):
        at=24+76*i;k,source,count=struct.unpack_from('<3I',bank,at)
        need(k>last and source and count and k in rows,'model owner identity');last=k
        v=r.rec(raw,rows,k);need(hashlib.sha256(v).digest()==bank[at+44:at+76],'native model payload')
        out.extend(struct.pack('<II',k,len(v))+v)
    with Path(a.out).open('xb') as f:f.write(out)
    print(n,len(out),sha(out))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('helper','owners','index','index-sha','models','models-sha','out'):p.add_argument('--'+k,required=True)
    build(p.parse_args())
