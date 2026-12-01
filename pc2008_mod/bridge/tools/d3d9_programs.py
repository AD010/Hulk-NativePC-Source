"""Read native SM2/SM3 program boundaries from original PC effect records.

A DWORD containing 0000FFFF inside a comment, DEF immediate or other
instruction payload is not the END instruction. No shader bytes are written.
"""
import struct

VERSIONS={0xfffe0200:'VS',0xffff0200:'PS',0xfffe0300:'VS',0xffff0300:'PS'}
MAX_PROGRAM_BYTES=524288

def word(data,offset):
    return struct.unpack_from('<I',data,offset)[0]

def program_end(data,start):
    if start<0 or start+12>len(data) or word(data,start) not in VERSIONS:
        raise ValueError('invalid native D3D9 version/extent')
    end=min(len(data),start+MAX_PROGRAM_BYTES)
    at=start+4
    ctab=False
    while at+4<=end:
        token=word(data,at)
        op=token&0xffff
        if op==0xffff:
            if token!=0xffff or not ctab:
                raise ValueError('invalid D3D9 END/CTAB')
            return at+4
        if op==0xfffe:
            count=(token>>16)&0x7fff
            if token&0x80000000 or not count or at+4*(1+count)>end:
                raise ValueError('invalid D3D9 comment extent')
            if data[at+4:at+8]==b'CTAB':
                if ctab or count<8 or word(data,at+8)!=28:
                    raise ValueError('invalid D3D9 CTAB header')
                ctab=True
        else:
            count=(token>>24)&15
            if token&0x80000000 or at+4*(1+count)>end:
                raise ValueError('invalid D3D9 instruction extent')
        at+=4*(1+count)
    raise ValueError('D3D9 program has no bounded END')

def scan_programs(data):
    """Original EoR embeds version + CTAB comment, without DWORD alignment.
    Skip whole validated programs so embedded marker bytes cannot duplicate IDs.
    """
    cursor=0
    while True:
        pos=data.find(b'CTAB',cursor)
        if pos<0:return
        cursor=pos+4
        start=pos-8
        if start<0 or word(data,start) not in VERSIONS:
            continue
        comment=word(data,start+4)
        if comment&0xffff!=0xfffe:
            continue
        stop=program_end(data,start)
        yield start,stop,word(data,start)
        cursor=stop
