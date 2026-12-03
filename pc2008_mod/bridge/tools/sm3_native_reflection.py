"""Read actual FXC SM3 CTAB and DCL tokens, never infer a material ABI.
A linkage check is a necessary static condition, not driver/game acceptance.
"""
import struct

from compile_sm3_spirv import check_native, PROFILES

LIMITS = {1: (16,16,256,4), 2:(16,16,224,16)}
USAGE = ('POSITION','BLENDWEIGHT','BLENDINDICES','NORMAL','PSIZE','TEXCOORD',
         'TANGENT','BINORMAL','TESSFACTOR','POSITIONT','COLOR','FOG','DEPTH','SAMPLE')


def require(ok, message):
    if not ok:
        raise ValueError(message)


def reflect_ctab(data, stage):
    require(len(data)>=28, 'CTAB header extent')
    size, creator, version, count, offset, flags, target = struct.unpack_from('<7I',data)
    require(size==28 and version==PROFILES[stage][1] and count<=256 and
            (count==0 or 28<=offset<=len(data) and offset+20*count<=len(data)), 'CTAB header')
    def name(at):
        require(28<=at<len(data),'CTAB string offset')
        end=data.find(b'\0',at,min(at+512,len(data)))
        require(end>at,'CTAB string extent')
        return data[at:end].decode('ascii')
    compiler, profile = name(creator), name(target)
    require(profile==PROFILES[stage][0],'CTAB target mismatch')
    rows, names = [], set()
    for i in range(count):
        n,rs,reg,slots,reserved,ty,default=struct.unpack_from('<I4H2I',data,offset+20*i)
        symbol=name(n)
        require(symbol not in names,'CTAB duplicate symbol')
        require(rs<4,'CTAB register set')
        require(slots>0,'CTAB zero register count')
        require(reg+slots<=LIMITS[stage][rs],
                f'CTAB register extent: stage={stage} set={rs} start={reg} count={slots}')
        require(28<=ty<=len(data)-16,'CTAB type offset')
        require(not default or 28<=default<len(data),'CTAB default offset')
        cls,typ,r,c,e,m,mo=struct.unpack_from('<6HI',data,ty)
        require(0<=cls<=5 and 1<=r<=4 and 1<=c<=4 and e>0 and
                (not m and not mo or m>0 and 28<=mo and mo+8*m<=len(data)), 'CTAB type extent')
        # Preserve unknown struct layouts for investigation; never treat a
        # struct or an array as a verified one-register leaf binding.
        rows.append({'name':symbol,'set':rs,'register':reg,'registers':slots,
                     'class':cls,'type':typ,'rows':r,'columns':c,'elements':e,'members':m,
                     'default_offset':default})
        names.add(symbol)
    return {'compiler':compiler,'profile':profile,'bindings':rows}


def reflect(code, stage, strict_ctab=True):
    check_native(code, stage)
    words=struct.unpack('<%dI'%(len(code)//4),code)
    at=1;ctab=None;ctab_seen=False;ctab_error=None;declarations=[]
    while at<len(words):
        token=words[at];op=token&65535
        if op==65535:break
        if op==65534:
            count=(token>>16)&32767
            if words[at+1]==0x42415443:
                require(not ctab_seen,'duplicate CTAB')
                ctab_seen=True
                try:
                    ctab=reflect_ctab(code[(at+2)*4:(at+1+count)*4],stage)
                except (ValueError,struct.error,UnicodeError) as exc:
                    if strict_ctab:raise
                    ctab_error=str(exc)
        else:
            count=(token>>24)&15
            if op==31:
                require(count==2,'DCL operand count')
                semantic,dst=words[at+1:at+3]
                require(dst&0x80000000 and semantic&0x80000000,'DCL operand marker')
                rt=((dst>>28)&7)|((dst>>8)&24)
                register=dst&2047;mask=(dst>>16)&15
                require(mask!=0,'DCL empty mask')
                if rt in (1,6):
                    usage=semantic&15;index=(semantic>>16)&15
                    require(usage<len(USAGE),'DCL usage')
                    declarations.append({'kind':'input' if rt==1 else 'output',
                                         'register':register,'mask':mask,
                                         'semantic':USAGE[usage]+str(index)})
                elif rt==10:
                    declarations.append({'kind':'sampler','register':register,'mask':mask,
                                         'texture_type':(semantic>>27)&15})
                elif rt==17 and stage==2:
                    require(register in (0,1),'unknown PS miscellaneous input')
                    declarations.append({'kind':'misc','register':register,'mask':mask,
                                         'semantic':('VPOS','VFACE')[register]})
                else:
                    raise ValueError('unrecognized SM3 DCL register type')
        at+=1+count
    return {'stage':stage,'ctab':ctab,'declarations':declarations,'ctab_error':ctab_error}


def semantic_map(report,kind):
    result={}
    for d in report['declarations']:
        if d['kind']!=kind:continue
        require(d['semantic'] not in result,'duplicate DCL semantic')
        result[d['semantic']]=d['mask']
    return result


def pair_linkage(vs,ps):
    require(vs['stage']==1 and ps['stage']==2,'pair stages')
    outputs=semantic_map(vs,'output')
    inputs=semantic_map(ps,'input')
    missing=sorted(n for n,m in inputs.items() if n not in outputs or (outputs[n]&m)!=m)
    position=outputs.get('POSITION0',outputs.get('POSITIONT0',0))==15
    return {'declaration_linkage':position and not missing,'position_output':position,
            'missing_or_partial':missing,'vs_outputs':outputs,'ps_inputs':inputs,
            'runtime_verified':False}
