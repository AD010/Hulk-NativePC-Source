"""Typed original ERAnim stream migration, scoped to fixed event records.
Original x86 loader 005e99bd and subordinate readers. Compressed bitstream
is preserved as numeric uint32 words; no interpolation or pose equivalence
is inferred. Embedded polymorphic event graphs fail closed.
"""
import hashlib,struct,zlib
IMAGE='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
CODE=(
    (0x5e99bd,0x5e9c4d,'17140c38f91ef828c766e4a5068b0abbf88de1c1702607000173485c5bb936df'),
    (0x580459,0x58046f,'e74a3c8d1d7f352bb98662bb645c1ed5ac586aaedc3d19420ecf08cda12e68dd'),
    (0x472f60,0x472f79,'94d40a1f46eaa5aad15b7fe49f57f8fc66789354f1a22ba9cdfc15dca0e50656'),
    (0x6058b0,0x6058c9,'bc3a15e1fbf8bd530d825c9bb391e36b1e928f8237641e85191c72be6a483697'),
    (0x606830,0x606849,'3afa57696de84cefff8f78a2e315e1b343facfa3f42c1a12131e77a65e32f578'),
    (0x5f2f54,0x5f2f95,'7e32deea64191fc5973154eb2bdb18b729f30dff886cfbcb01f061521c1453f3'),
    (0x5e9519,0x5e95ba,'e1b04d75c7c7c51cf9bc8d0f2d51035f743edd2db949f3f64795aa132986e118'),
    (0x5e9892,0x5e98d8,'bcc91f9854fb842f2a1fa2c8a2dd2860f3c37a17ed4d34be148bf5f1483af7f9'),
    (0x5e95ba,0x5e9613,'93363b5cc3b4e041ee416efb093475e21bbcfa295d89245cea42c070a4012e7e'),
    (0x601b80,0x601b99,'b8fec1960a421d452cb766175eb513a571b59904259ebc303348f1d0e71ad077'),
    (0x5f3022,0x5f3063,'c49c410701d4599fd944252aa57f958d74c89ca347dcbe463b5a095c27e63a13'),
    (0x615770,0x615791,'eefbd8be372e1dbdbbb103ab39b2f75a374da1fab2839b7a5cc9a34abec9932c'),
    (0x604e40,0x604eae,'038c293629ce1983f651bc56a46550dff738c95d2c285b8aba1268eabfaa0130'),
    (0x5a32a7,0x5a32bd,'cf7b9d3945c90d40804eda37a432544167488d76e0722d56963659fc87c29383'),
)
class UnsupportedEventGraph(ValueError):pass

def need(ok,msg):
    if not ok:raise ValueError(msg)
def sha(b):return hashlib.sha256(b).hexdigest()
def authenticate(exe):
    return sha(exe)==IMAGE and all(sha(exe[a-0x400e00:b-0x400e00])==h for a,b,h in CODE)

def convert(raw,key,source,target,new_name=None,graph_reader=None):
    need(source in ('<','>') and target in ('<','>') and isinstance(raw,bytes) and 0<len(raw)<=4<<20,'animation extent/order')
    z=raw.find(b'\0',0,240);need(z>0,'animation name extent');name=raw[:z]
    need(all(32<=v<127 for v in name) and zlib.crc32(name.upper())==key,'animation identity')
    dest=name if new_name is None else new_name
    need(isinstance(dest,bytes) and 0<len(dest)<240 and all(32<=v<127 for v in dest),'animation destination name')
    result=bytearray(dest+b'\0');at=z+1
    def read(fmt):
        nonlocal at
        n=struct.calcsize(source+fmt);need(n<=len(raw)-at,'animation field extent')
        v=struct.unpack_from(source+fmt,raw,at);at+=n;result.extend(struct.pack(target+fmt,*v));return v
    def words(n):
        nonlocal at
        need(0<=n<=1_000_000 and n<=(len(raw)-at)//4,'animation word count')
        if n:
            # Keep every original uint32 word, including unused last-word bits.
            b=raw[at:at+4*n];at+=4*n
            if source==target:result.extend(b)
            else:
                q=bytearray(len(b));q[0::4]=b[3::4];q[1::4]=b[2::4];q[2::4]=b[1::4];q[3::4]=b[0::4];result.extend(q)
    def string(limit):
        nonlocal at
        stop=raw.find(b'\0',at,min(len(raw),at+limit));need(stop>=at,'event string extent')
        result.extend(raw[at:stop+1]);at=stop+1
    graph_objects=graph_refs=0
    frames,flags,n=read('3I');need(frames<=100000 and n<=65536,'animation header extent');words(n)
    read('4I');tracks,=read('I');need(tracks<=4096,'animation track count');words(3*tracks)
    read('6I');constants,=read('I');need(constants<=65536,'constant count');words(constants)
    bits,=read('I');need(bits<=len(raw)*8,'compressed bit count');words((bits+31)//32)
    read('3IB4I2B3I');events,=read('I');need(events<=65536 and events<=(len(raw)-at)//80,'event count')
    for _ in range(events):
        event=read('20I');typ=event[-1]
        if typ in (0,2):
            n,=read('I')
            if n:
                if graph_reader is None:raise UnsupportedEventGraph('original polymorphic event graph')
                objects,refs=graph_reader(n,read,words,string);graph_objects+=objects;graph_refs+=refs
            # 604e40 returns null on a zero count; no graph footer follows.
    need(at==len(raw),'animation trailing bytes')
    return bytes(result),{'frames':frames,'tracks':tracks,'constants':constants,'bits':bits,'events':events,**({'graph_objects':graph_objects,'graph_refs':graph_refs} if graph_reader else {})}
