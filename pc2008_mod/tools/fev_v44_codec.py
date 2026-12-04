"""Lossless structural codec for the original Hulk FEV1 v0x2C corpus.
This is an offline codec, not a runtime FMOD playback test.
"""
import re
import struct
from collections import defaultdict
import zlib

def hn(ok, message):
    if not ok:
        raise ValueError(message)

BANKPAT = re.compile(b'[A-Za-z0-9_]+_(?:preloadsamples|streams)_[0-9]+\\x00')

def read_fstr(raw,at,maxn=1024):
 n,=struct.unpack_from('<I',raw,at);at+=4
 hn(0<n<=maxn and at+n<=len(raw) and raw[at+n-1]==0 and 0 not in raw[at:at+n-1],'FEV string')
 return raw[at:at+n-1],at+n


def parse_defs(raw,start):
 n,=struct.unpack_from('<I',raw,start);at=start+4;hn(n<=10000,'definition count');defs=[]
 for i in range(n):
    a=at;name,at=read_fstr(raw,at);fields=struct.unpack_from('<16I',raw,at);at+=64
    nw=fields[-1];hn(nw<=1000,'wave count');waves=[]
    for j in range(nw):
      ty,weight=struct.unpack_from('<II',raw,at);at+=8
      if ty==0:
        path,at=read_fstr(raw,at);bank,at=read_fstr(raw,at);ord,dur=struct.unpack_from('<II',raw,at);at+=8
        waves.append((path,bank,ord,dur,weight))
      elif ty==2:waves.append((None,None,None,None,weight))
      else:raise ValueError('wave type '+str(ty))
    defs.append((name,raw[a:at],fields,waves))
 hn(raw[at:]==bytes(4),'trailing FEV data '+str(len(raw)-at))
 return defs

def parse_cat(raw,at,path=()):
 nm,at=read_fstr(raw,at);a=at;volume,pitch,streams,beh,n=struct.unpack_from('<2f3I',raw,at);at+=20
 hn(n<=1000 and beh<=4,'category');paths=[path+(nm,)]
 for _ in range(n):
    at,p2=parse_cat(raw,at,path+(nm,));paths.extend(p2)
 return at,paths


def fev_group_start(raw):
 z=raw.find(b'\0',1,240)
 hn(z>1 and raw[0]==1 and raw[z+5:z+13]==b'FEV1\0\0,\0','FEV1 v0x2C header')
 decl=list(BANKPAT.finditer(raw));hn(len(decl)>=4,'bank declarations')
 last=decl[3].end();at,paths=parse_cat(raw,last);n,=struct.unpack_from('<I',raw,at);hn(n<=1000,'root groups');return at+4,n,paths


def fev_props(raw,at):
 n,=struct.unpack_from('<I',raw,at);at+=4;hn(n<=1000,'user property count')
 for _ in range(n):
    nm,at=read_fstr(raw,at);kind,=struct.unpack_from('<I',raw,at);at+=4
    if kind in (0,1):at+=4
    elif kind==2:_,at=read_fstr(raw,at)
    else:raise ValueError('user property kind')
 return at


def fev_event(raw,at,defs,psize=28):
 start=at;nm,at=read_fstr(raw,at);at+=124;lc,=struct.unpack_from('<I',raw,at);at+=4;hn(lc<=128,'layer count')
 refs=[]
 for _ in range(lc):
    ty,priority,control,ni,ne=struct.unpack_from('<5H',raw,at);at+=10;hn((ty==2 or ty==0 and ni==0 and ne==0) and ni<=1024 and ne<=1024,'layer header')
    for j in range(ni):
      idx,=struct.unpack_from('<H',raw,at);hn(idx<len(defs),'sounddef index');refs.append((at-start,idx));at+=66
    for j in range(ne):
      a,n=struct.unpack_from('<2I',raw,at);at+=8
      hn(n<=240 and at+n<=len(raw) and (not n or raw[at+n-1]==0),'envelope name');at+=n
      c,typ,points=struct.unpack_from('<3I',raw,at);at+=12;hn(points<=10000,'envelope points')
      at+=12*points+8
 pc,=struct.unpack_from('<I',raw,at);at+=4;hn(pc<=128,'parameter count')
 for _ in range(pc):
    pn,at=read_fstr(raw,at);n,=struct.unpack_from('<I',raw,at+24);hn(n<=1024,'parameter array');at+=28+4*n
 at=fev_props(raw,at);unknown,=struct.unpack_from('<I',raw,at);at+=4;cat,at=read_fstr(raw,at)
 hn(unknown==1,'category marker')
 return at,(nm,raw[start:at],refs,cat)

def fev_gparse(raw,at,defs,psize=28,path=()):
 start=at;nm,at=read_fstr(raw,at);at=fev_props(raw,at);n,ec=struct.unpack_from('<2I',raw,at);at+=8;hn(n<=1000 and ec<=10000,'group count')
 header=raw[start:at];groups=[];events=[]
 for _ in range(n):at,g=fev_gparse(raw,at,defs,psize,path+(nm,));groups.append(g)
 for _ in range(ec):
    try:at,event=fev_event(raw,at,defs,psize)
    except Exception as exc:raise ValueError(f'{nm!r} event {_} at {at}: {exc}') from exc
    events.append(event)
 return at,(nm,header,groups,events)


def fev_groups(raw,defs,psize=28):
 at,n,paths=fev_group_start(raw);prefix=raw[:at];gs=[]
 for _ in range(n):at,g=fev_gparse(raw,at,defs,psize);gs.append(g)
 return at,prefix,gs


class DefLimit:
 def __len__(self):return 65536

def parse_fev_full(raw):
 end,pre,gs=fev_groups(raw,DefLimit());defs=parse_defs(raw,end)
 def chk(groups):
    for g in groups:
      for nm,body,refs,cat in g[3]:hn(all(i<len(defs) for _,i in refs),'bad def')
      chk(g[2])
 chk(gs)
 return end,pre,gs,defs

def list_events(gs,path=()):
 for g in gs:
    for e in g[3]:yield path+(g[0],),e
    yield from list_events(g[2],path+(g[0],))


def parse_cattree(raw,at):
 start=at;name,at=read_fstr(raw,at);fields=raw[at:at+16];n,=struct.unpack_from('<I',raw,at+16);at+=20;hn(n<=1000,'category children');children=[]
 for _ in range(n):at,node=parse_cattree(raw,at);children.append(node)
 return at,(name,fields,children)

def pack_cattree(node):
 name,fields,children=node
 return struct.pack('<I',len(name)+1)+name+b'\0'+fields+struct.pack('<I',len(children))+b''.join(pack_cattree(n) for n in children)

def cat_paths(tree,path=()):
 name,fields,children=tree;path=path+(name,);return {path:fields,**{k:v for c in children for k,v in cat_paths(c,path).items()}}

def cat_extend(pc,xb,needed,path=()):
 name,fields,children=pc;xn,xf,xc=xb;hn(name==xn,'category root mismatch')
 path=path+(name,);xs={c[0]:c for c in xc};ps={c[0]:c for c in children}
 out=[]
 for c in children:
    out.append(cat_extend(c,xs[c[0]],needed,path) if c[0] in xs and any(q[:len(path)+1]==path+(c[0],) for q in needed) else c)
 for c in xc:
    if c[0] not in ps and any(q[:len(path)+1]==path+(c[0],) for q in needed):out.append(c)
 return name,fields,out

def category_info(raw):
 start=list(BANKPAT.finditer(raw))[:4][-1].end();end,tree=parse_cattree(raw,start)
 hn(pack_cattree(tree)==raw[start:end],'category byte replay')
 return start,end,tree

def cat_resolve(cat,tree):
 paths=cat_paths(tree)
 if cat==tree[0]:return (tree[0],)
 q=(tree[0],)+tuple(cat.split(b'/'))
 hn(q in paths,'category missing '+str(q));return q

def pack_group(g):
 name,header,sub,events=g;h=bytearray(header);struct.pack_into('<2I',h,len(h)-8,len(sub),len(events))
 return bytes(h)+b''.join(pack_group(c) for c in sub)+b''.join(e[1] for e in events)

def pack_fev(pre,gs,defs):
 return pre+b''.join(pack_group(g) for g in gs)+struct.pack('<I',len(defs))+b''.join(d[1] for d in defs)+bytes(4)

def merge_events(oldraw, srcraw, wanted):
 old=parse_fev_full(oldraw);src=parse_fev_full(srcraw)
 wanted=set(wanted)
 oldmap={path:[] for path,_ in list_events(old[2])}
 wanted_events=[(path,e) for path,e in list_events(src[2]) if zlib.crc32(e[0].upper()) in wanted]
 hn(len(wanted_events)==len(wanted),'wanted event census')
 olddefs=list(old[3]);srcdefs=src[3];native_map={};addition=defaultdict(list)
 used={i for _,e in wanted_events for _,i in e[2]}
 for i in sorted(used):
    d=srcdefs[i];same=[j for j,v in enumerate(olddefs) if v[0]==d[0]]
    if same:
      hn(len(same)==1 and olddefs[same[0]][1]==d[1],'conflicting sound definition')
      native_map[i]=same[0]
    else:native_map[i]=len(olddefs);olddefs.append(d)
 for path,e in wanted_events:
    nm,body,refs,cat=e;hn(path in oldmap,'new event group unsupported')
    data=bytearray(body);rr=[]
    for at,idx in refs:
      j=native_map[idx];struct.pack_into('<H',data,at,j);rr.append((at,j))
    # reverse only sounddef indexes
    back=bytearray(data)
    for at,idx in refs:struct.pack_into('<H',back,at,idx)
    hn(bytes(back)==body,'event body roundtrip')
    addition[path].append((nm,bytes(data),rr,cat))
 def mg(g,path=()):
    pth=path+(g[0],)
    return g[0],g[1],[mg(c,pth) for c in g[2]],g[3]+addition[pth]
 gg=[mg(g) for g in old[2]]
 st,ed,tree=category_info(oldraw);_,_,xtree=category_info(srcraw)
 needcats={cat_resolve(e[3],xtree) for _,e in wanted_events}
 ntree=cat_extend(tree,xtree,needcats)
 hn(all(cat_paths(ntree)[p]==v for p,v in cat_paths(tree).items()),'PC categories changed')
 hn(all(q in cat_paths(ntree) for q in needcats),'missing new category')
 pre=old[1][:st]+pack_cattree(ntree)+old[1][ed:]
 native=pack_fev(pre,gg,olddefs)
 parsed=parse_fev_full(native);hn(pack_fev(parsed[1],parsed[2],parsed[3])==native,'merged FEV replay')
 # All original event blocks and definition ordinals unchanged
 current={path+(e[0],):e for path,e in list_events(parsed[2])}
 for path,e in list_events(old[2]):hn(current[path+(e[0],)]==e,'original event changed')
 hn(parsed[3][:len(old[3])]==old[3],'original definition changed')
 for path,e in wanted_events:
    n=current[path+(e[0],)]
    hn([olddefs[j][1] for _,j in n[2]]==[srcdefs[j][1] for _,j in e[2]],'new event definition semantics changed')

 return native
