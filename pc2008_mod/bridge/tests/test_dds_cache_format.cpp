#include "../tools/DdsCacheFormat.h"
#include <cassert>
#include <vector>
using namespace hulkpc::dds;
static std::vector<uint8_t> Dds(unsigned w,unsigned h,unsigned n,unsigned bytes) {
  size_t size=128;unsigned a=w,b=h;
  for(unsigned i=0;i<n;++i){size+=((a+3)/4)*((b+3)/4)*bytes;a=a>1?a/2:1;b=b>1?b/2:1;}
  std::vector<uint8_t> p(size);
  auto set=[&](unsigned offset,unsigned value){for(unsigned i=0;i<4;++i)p[offset+i]=uint8_t(value>>(8*i));};
  set(0,0x20534444);set(4,124);set(12,h);set(16,w);set(28,n);set(76,32);set(80,4);set(84,bytes==8?0x31545844:0x35545844);
  return p;
}
int main(){
  auto p=Dds(4,4,1,8),q=Dds(8,8,2,8);Info a,b;
  assert(Parse(p.data(),p.size(),a));assert(Parse(q.data(),q.size(),b));assert(Upgrade(a,b));assert(!Upgrade(b,a));
  assert(!Upgrade(a,a));assert(Upgrade(a,a,true));assert(!Upgrade(b,a,true));
  assert(!Parse(q.data(),q.size()-1,b));q[112]=1;assert(!Parse(q.data(),q.size(),b));
  auto cube=Dds(4,4,4,8);assert(!Parse(cube.data(),cube.size(),b));
  auto wrong=Dds(8,4,1,8);assert(Parse(wrong.data(),wrong.size(),b));assert(!Upgrade(a,b));
  auto fmt=Dds(8,8,1,16);assert(Parse(fmt.data(),fmt.size(),b));assert(!Upgrade(a,b));
}
