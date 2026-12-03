"""Typed tail codec of original EoR ShaderEffects. Structural conversion only."""
import struct

def need(ok,message):
    if not ok:raise ValueError(message)

def decode_tail(raw, header, endian):
    need(endian in ('<','>') and len(header)==14,'header or endian')
    h=struct.unpack(endian+'6B4H',header)
    at=0
    def take(fmt):
        nonlocal at
        size=struct.calcsize(endian+fmt)
        need(size<=len(raw)-at,'truncated effect table')
        row=struct.unpack_from(endian+fmt,raw,at);at+=size;return row
    def rows(count,fmt):
        need(count<=65535 and struct.calcsize(endian+fmt)*count<=len(raw)-at,'effect table extent')
        return [take(fmt) for _ in range(count)]
    result={'groups7':rows(h[7],'II4B'),'groups8':rows(h[8],'II4B'),
            'groups9':rows(h[9],'2H'),'groups4':rows(h[4],'2H'),'groups6':rows(h[6],'4B'),
            'parameter_groups':[],'default_groups':[]}
    for _ in range(h[3]):
        desc=take('IHH10B5H');count=desc[1]
        result['parameter_groups'].append((desc,rows(count,'I'),rows(count,'I')))
    for _ in range(h[5]):
        count,hashes=take('2I')
        result['default_groups'].append((count,rows(hashes,'I'),rows(count,'4I')))
    need(at==len(raw),'unconsumed effect bytes')
    return result

def encode_tail(data,header,endian):
    need(endian in ('<','>') and len(header)==14,'header or endian')
    h=struct.unpack(endian+'6B4H',header);result=bytearray()
    def write(fmt,rows):
        for row in rows:result.extend(struct.pack(endian+fmt,*row))
    for key,index,fmt in (('groups7',7,'II4B'),('groups8',8,'II4B'),('groups9',9,'2H'),('groups4',4,'2H'),('groups6',6,'4B')):
        need(len(data[key])==h[index],'table count');write(fmt,data[key])
    need(len(data['parameter_groups'])==h[3] and len(data['default_groups'])==h[5],'group count')
    for desc,hashes,values in data['parameter_groups']:
        need(len(hashes)==len(values)==desc[1],'parameter count')
        write('IHH10B5H',[desc]);write('I',hashes);write('I',values)
    for count,hashes,values in data['default_groups']:
        need(len(values)==count,'default vector count')
        write('2I',[(count,len(hashes))]);write('I',hashes);write('4I',values)
    return bytes(result)

def convert_tail(raw,header,source,target):
    data=decode_tail(raw,header,source)
    other=struct.pack(target+'6B4H',*struct.unpack(source+'6B4H',header))
    payload=encode_tail(data,other,target)
    need(decode_tail(payload,other,target)==data,'tail conversion drift')
    return other,payload
