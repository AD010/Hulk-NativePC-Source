#pragma once
// Bounded original EoR LFXT BC1/BC2/BC3 conversion, equivalent to the offline
// xbox_texture_to_dds.py subset. No guest GPU/runtime.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <utility>
#include <cstddef>
namespace hulkpc::arc {
using Bytes=std::vector<uint8_t>;
constexpr size_t Limit=64u<<20;
inline uint32_t Be(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
inline uint32_t Le(const uint8_t* p){return uint32_t(p[3])<<24|uint32_t(p[2])<<16|uint32_t(p[1])<<8|p[0];}
inline void Put(Bytes& b,size_t p,uint32_t x){for(unsigned i=0;i<4;++i)b[p+i]=uint8_t(x>>(8*i));}
inline char Upper(char c){return c>='a'&&c<='z'?char(c-32):c;}
inline uint32_t Hash(const std::string& name){
  uint32_t c=~0u;for(char x:name){c^=uint8_t(Upper(x));for(int i=0;i<8;++i)c=(c>>1)^(0xedb88320u&uint32_t(-int(c&1)));}return ~c;
}
inline bool Name(const Bytes& b,const char* magic,uint32_t key,std::string& name,size_t& base){
  if(b.size()<6||std::memcmp(b.data(),magic,4))return false;
  size_t i=4;for(;i<b.size()&&i<133&&b[i];++i)
    if(b[i]<33||b[i]>126||b[i]=='/'||b[i]=='\\')return false;
  if(i==4||i>=b.size()||i>=133||b[i])return false;
  name.assign(reinterpret_cast<const char*>(b.data()+4),i-4);base=i+1;return Hash(name)==key;
}
inline bool PlatformUi(std::string n){
  for(auto& c:n)c=Upper(c);
  return n.rfind("UI_",0)==0||n.rfind("HUD_",0)==0||n.rfind("FRONTEND_",0)==0||n.rfind("SYSTEM_",0)==0;
}
struct Desc{uint32_t fmt{},w{},h{};};
inline bool Descriptor(const Bytes& b,Desc& d){
  if(b.size()<52)return false;auto p=b.data()+b.size()-52;
  const uint32_t fixed[]={3,1,0,0,0,0xffff0000,0xffff0000};
  for(unsigned i=0;i<7;++i)if(Be(p+4*i)!=fixed[i])return false;
  auto f=Be(p+32),wh=Be(p+36);
  if((f!=18&&f!=19&&f!=20)||Be(p+40)!=0xd10||(wh>>26))return false;
  d={f,(wh&8191)+1,((wh>>13)&8191)+1};return true;
}
inline bool Metric(const uint8_t* p,uint32_t w,uint32_t h){
  uint32_t u=Be(p);float f;std::memcpy(&f,&u,4);
  const double expected=std::sqrt(double(w)*h);
  return std::isfinite(f)&&std::abs(f-expected)<=std::max(0.01,expected*2e-5);
}
inline size_t Storage(uint32_t w,uint32_t h,unsigned bpb){
  return size_t(((w+127)/128)*32)*(((h+127)/128)*32)*bpb;
}
inline size_t Tile(uint32_t x,uint32_t y,uint32_t pitch,unsigned bpb){
  const size_t macro=(size_t(y>>5)*(pitch>>5)+(x>>5))<<6;
  const size_t micro=(((y>>1)&7)<<3)|(x&7);
  const size_t v=(macro|micro)<<(bpb==8?3:4);
  auto bank=(y>>4)&1,pipe=((x>>3)&3)^(((y>>3)&1)<<1);
  return ((y&1)<<4)|(pipe<<6)|(bank<<11)|(v&15)|(((v>>4)&1)<<5)|(((v>>5)&7)<<8)|((v>>8)<<12);
}
struct Mip{uint32_t w,h;const uint8_t* data;size_t size;};
inline bool Decode(const Bytes& b,uint32_t key,const Bytes* stream,Bytes& out,bool residentOnly=false){
  if(stream&&residentOnly)return false;
  std::string name;size_t base=0;Desc d;
  if(b.size()<60||b.size()>Limit||!Name(b,"LFXT",key,name,base)||!Descriptor(b,d)||base+22>b.size())return false;
  size_t outer=0;
  for(size_t i=base;i+8<=b.size()&&i<=base+128;++i)
    if(b.size()-i>=60&&Be(b.data()+i)==b.size()-i-4&&Be(b.data()+i+4)==b.size()-i-8){
      if(outer)return false;outer=i;
    }
  if(!outer||outer<base+22||(Be(b.data()+base+1)&65535)!=d.w||(Be(b.data()+base+5)&65535)!=d.h)return false;
  const unsigned bpb=d.fmt==18?8:16;
  std::vector<Mip> mips;
  size_t resident=outer+8,end=b.size()-52;
  if(stream||residentOnly){
    size_t link=0;const uint32_t sk=Hash(name+"_STREAM");
    for(size_t off:{size_t(34),size_t(22)})
      if(base+off+4<=outer&&Be(b.data()+base+off)==sk){if(link)return false;link=base+off;}
    if(!link||link+8>=outer)return false;
    const unsigned count=b[link+8];
    if(!count||count>13||link+9+8*count!=outer||
       !Metric(b.data()+base+9,d.w,d.h))return false;
    const uint64_t highW=uint64_t(d.w)<<count,highH=uint64_t(d.h)<<count;
    if(highW>8192||highH>8192)return false;
    if(stream){
      Desc hi;const auto& st=*stream;
      if(st.size()<56||st.size()>Limit||Be(st.data())!=st.size()-4||
         !Descriptor(st,hi)||hi.fmt!=d.fmt||hi.w!=highW||hi.h!=highH)return false;
    }
    size_t cursor=4;
    for(unsigned i=0;i<count;++i){
      const uint32_t w=uint32_t(highW>>i),h=uint32_t(highH>>i);
      const size_t n=Storage(w,h,bpb);
      if(!w||!h||n%4096||n>Limit||cursor>Limit-n||
         Be(b.data()+link+9+8*i)!=n||!Metric(b.data()+link+13+8*i,w,h))return false;
      if(stream){
        if(cursor>stream->size()-52||n>stream->size()-52-cursor)return false;
        mips.push_back({w,h,stream->data()+cursor,n});
      }
      cursor+=n;
    }
    if(stream&&cursor!=stream->size()-52)return false;
  }else{
    const auto word=Be(b.data()+b.size()-24);
    if(outer!=base+22||b[base+21]||Be(b.data()+base+13)!=1||
       Be(b.data()+base+17)!=end-resident||(word&3)!=2||!(word>>31)||
       Be(b.data()+b.size()-8)||Be(b.data()+b.size()-4)!=0xa00||
       ((word>>22)&511)*32!=((d.w+127)/128)*128||end-resident!=Storage(d.w,d.h,bpb))return false;
  }
  uint32_t w=d.w,h=d.h;
  while(resident<end){
    size_t n=Storage(w,h,bpb);
    if(n>end-resident||mips.size()>=14)return false;
    mips.push_back({w,h,b.data()+resident,n});resident+=n;
    if(w==1&&h==1)break;
    w=std::max(1u,w/2);h=std::max(1u,h/2);
  }
  if(resident!=end||mips.empty())return false;
  w=mips[0].w;h=mips[0].h;
  size_t total=128;uint32_t mw=w,mh=h;
  for(size_t i=0;i<mips.size();++i){
    const auto& m=mips[i];
    if(m.w!=mw||m.h!=mh||(mw==1&&mh==1&&i+1!=mips.size()))return false;
    total+=size_t((mw+3)/4)*((mh+3)/4)*bpb;
    if(total>Limit)return false;
    mw=std::max(1u,mw/2);mh=std::max(1u,mh/2);
  }
  Bytes result(total);Put(result,0,0x20534444);Put(result,4,124);
  Put(result,8,0x81007|(mips.size()>1?0x20000:0));Put(result,12,h);Put(result,16,w);
  Put(result,20,((w+3)/4)*((h+3)/4)*bpb);Put(result,28,uint32_t(mips.size()));
  Put(result,76,32);Put(result,80,4);Put(result,84,d.fmt==18?0x31545844u:(d.fmt==19?0x33545844u:0x35545844u));
  Put(result,108,0x1000|(mips.size()>1?0x400008:0));
  size_t pos=128;
  for(const auto& m:mips){
    const uint32_t bx=(m.w+3)/4,by=(m.h+3)/4,pitch=(bx+31)&~31u;
    for(uint32_t y=0;y<by;++y)for(uint32_t x=0;x<bx;++x){
      const size_t at=Tile(x,y,pitch,bpb);
      if(at>m.size||bpb>m.size-at)return false;
      std::memcpy(result.data()+pos,m.data+at,bpb);pos+=bpb;
    }
  }
  out=std::move(result);return true;
}
}
