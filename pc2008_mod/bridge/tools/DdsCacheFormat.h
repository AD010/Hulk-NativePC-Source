#pragma once
#include <cstddef>
#include <cstdint>
namespace hulkpc::dds {
struct Info { uint32_t width{},height{},levels{},format{}; };
inline uint32_t U32(const uint8_t* p) {
  return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
}
inline bool Parse(const void* data,size_t size,Info& out) {
  if(!data || size<128 || size>(64u<<20))return false;
  auto p=static_cast<const uint8_t*>(data);
  if(U32(p)!=0x20534444u || U32(p+4)!=124 || U32(p+76)!=32 ||
     !(U32(p+80)&4) || U32(p+112)!=0)return false;
  Info d{U32(p+16),U32(p+12),U32(p+28),U32(p+84)};
  if(!d.levels)d.levels=1;
  if(!d.width || !d.height || d.width>8192 || d.height>8192 ||
     (d.format!=0x31545844u && d.format!=0x35545844u))return false;
  const uint32_t bytes=d.format==0x31545844u?8:16;
  uint64_t expected=128; uint32_t w=d.width,h=d.height;
  for(uint32_t i=0;i<d.levels;++i) {
    expected+=uint64_t((w+3)/4)*((h+3)/4)*bytes;
    if(w==1 && h==1 && i+1!=d.levels)return false;
    w=w>1?w/2:1; h=h>1?h/2:1;
  }
  if(expected!=size)return false;
  out=d;return true;
}
inline bool Upgrade(const Info& a,const Info& b,bool includeSameResolution=false) {
  return a.format==b.format && b.width>=a.width && b.height>=a.height &&
    (includeSameResolution || b.width>a.width || b.height>a.height) && b.levels>=a.levels &&
    uint64_t(b.width)*a.height==uint64_t(b.height)*a.width;
}
}
