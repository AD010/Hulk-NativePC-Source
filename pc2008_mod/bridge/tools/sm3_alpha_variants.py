"""Specialize only the XenosRecomp alpha-test selector in pinned PS modules.
The native host must choose the alpha-off or alpha-on variant from actual
material state, and bind the original alpha threshold. No runtime approval.
"""
import struct


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def decode_string(words):
    return struct.pack('<%dI'%len(words),*words).split(b'\0',1)[0]


def instructions(code):
    require(len(code)>=20 and len(code)%4==0, 'SPIR-V extent')
    w=struct.unpack('<%dI'%(len(code)//4),code)
    require(w[0]==0x07230203 and w[4]==0, 'SPIR-V header')
    at=5
    while at<len(w):
        size,op=w[at]>>16,w[at]&65535
        require(size and at+size<=len(w), 'SPIR-V instruction extent')
        yield at,op,w[at+1:at+size]
        at+=size


def specialize_alpha(code, enabled):
    require(type(enabled) is bool, 'alpha selector must be boolean')
    rows=list(instructions(code))
    require([a[0] for _,op,a in rows if op==15]==[4], 'only pixel entrypoint supported')
    names={a[0]:decode_string(a[1:]) for _,op,a in rows if op==5}
    member_names={(a[0],a[1]):decode_string(a[2:]) for _,op,a in rows if op==6}
    shared=[i for i,n in names.items() if n==b'HulkSharedConstants']
    require(len(shared)==1,'shared constant identity')
    shared=shared[0]
    variables={a[1]:a for _,op,a in rows if op==59}
    pointers={a[0]:a for _,op,a in rows if op==32}
    structs={a[0]:a[1:] for _,op,a in rows if op==30}
    uints={a[0] for _,op,a in rows if op==21 and a[1:]==(32,0)}
    constants={a[1]:(a[0],a[2]) for _,op,a in rows if op==43 and len(a)==3}
    require(shared in variables and variables[shared][2]==2,'shared uniform storage')
    shared_type=pointers[variables[shared][0]][2]
    require(member_names.get((shared_type,4))==b'g_SpecFlags' and
            structs[shared_type][4] in uints,'source alpha flag ABI')
    uint=structs[shared_type][4]
    access=[a[1] for _,op,a in rows if op==65 and len(a)==4 and a[2]==shared and
            constants.get(a[3],(None,None))[1]==4]
    require(len(access)==1,'alpha field access count')
    loads=[a[1] for _,op,a in rows if op==61 and a[:1]==(uint,) and a[2]==access[0]]
    require(len(loads)==1,'alpha field load count')
    matches=[(at,a) for at,op,a in rows if op==199 and len(a)==4 and a[0]==uint and
             a[2]==loads[0] and constants.get(a[3])==(uint,2)]
    require(len(matches)==1,'alpha mask identity')
    at,a=matches[0]
    compare=[b for _,op,b in rows if op in (170,171) and len(b)==4 and b[2]==a[1] and
             constants.get(b[3])==(uint,0)]
    require(len(compare)==1,'alpha mask comparison identity')
    value=a[3] if enabled else compare[0][3]
    # OpCopyObject keeps the original SSA result/type. All code outside the
    # translator's alpha bit-test remains identical, including clip threshold.
    replacement=struct.pack('<4I',(4<<16)|83,a[0],a[1],value)
    result=code[:at*4]+replacement+code[(at+5)*4:]
    list(instructions(result))
    return result
