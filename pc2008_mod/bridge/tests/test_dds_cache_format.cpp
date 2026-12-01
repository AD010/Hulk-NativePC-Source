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
  // A failed loose cache lookup must not suppress a compatible archive DDS.
  const auto high=Dds(8,8,2,8);
  const auto truncated=std::vector<uint8_t>(high.begin(),high.end()-1);
  std::vector<uint8_t> result;
  unsigned archiveCalls=0;
  auto source=[&](auto& bytes){++archiveCalls;bytes=high;return true;};
  auto badLoose=[&](auto& bytes){bytes=truncated;return true;};
  assert(SelectUpgrade(p.data(),p.size(),a,false,result,b,badLoose,source));
  assert(result==high && archiveCalls==1 && b.width==8 && b.levels==2);
  auto wrongLoose=[&](auto& bytes){bytes=fmt;return true;};
  assert(SelectUpgrade(p.data(),p.size(),a,false,result,b,wrongLoose,source));
  assert(archiveCalls==2 && result==high);
  auto goodLoose=[&](auto& bytes){bytes=high;return true;};
  assert(SelectUpgrade(p.data(),p.size(),a,false,result,b,goodLoose,source));
  assert(archiveCalls==2);
  auto sameHeaderOnly=p;sameHeaderOnly[8]=1;
  auto noOp=[&](auto& bytes){bytes=sameHeaderOnly;return true;};
  assert(SelectUpgrade(p.data(),p.size(),a,true,result,b,noOp,source));
  assert(archiveCalls==3 && result==high);
  auto wrongSource=[&](auto& bytes){bytes=wrong;return true;};
  assert(!SelectUpgrade(p.data(),p.size(),a,false,result,b,badLoose,wrongSource));
  assert(result.empty());
  auto art=p;art[128]=1;
  auto validArt=[&](auto& bytes){bytes=art;return true;};
  assert(SelectUpgrade(p.data(),p.size(),a,true,result,b,validArt,source));
  assert(result==art && archiveCalls==3);
  // A valid DDS can still fail native texture creation. Visit the second
  // source only when the first candidate fails the consumer's acceptance.
  auto alternate=Dds(16,16,3,8);
  unsigned tried=0, converted=0;
  auto archive=[&](auto& bytes){++converted;bytes=alternate;return true;};
  auto consumer=[&](const auto&,const Info& candidate){++tried;return candidate.width==16;};
  assert(TryUpgrades(p.data(),p.size(),a,false,result,goodLoose,archive,consumer));
  assert(tried==2 && converted==1 && result==alternate);
  auto reject=[&](const auto&,const Info&){++tried;return false;};
  assert(!TryUpgrades(p.data(),p.size(),a,false,result,goodLoose,archive,reject));
  assert(tried==4 && converted==2 && result.empty());
  auto accept=[&](const auto&,const Info&){++tried;return true;};
  assert(TryUpgrades(p.data(),p.size(),a,false,result,goodLoose,archive,accept));
  assert(tried==5 && converted==2 && result==high);
  assert(TryUpgrades(p.data(),p.size(),a,false,result,badLoose,archive,accept));
  assert(tried==6 && converted==3 && result==alternate);
}
