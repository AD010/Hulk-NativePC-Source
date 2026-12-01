#include "../../src/TextureMipLimit.h"
#include <cassert>
#include <algorithm>
using namespace hulkpc;
using namespace hulkpc::texturecache;
static std::vector<uint8_t> MakeDDS(unsigned w,unsigned h,unsigned levels,unsigned block) {
  std::vector<uint8_t> bytes(128);
  auto put=[&](unsigned at,unsigned value){for(unsigned i=0;i<4;++i)bytes[at+i]=uint8_t(value>>(8*i));};
  put(0,0x20534444);put(4,124);put(12,h);put(16,w);put(28,levels);
  put(76,32);put(80,4);put(84,block==8?0x31545844:0x35545844);
  for(unsigned i=0;i<levels;++i){
    bytes.insert(bytes.end(),((w+3)/4)*((h+3)/4)*block,uint8_t(i+1));
    w=w>1?w/2:1;h=h>1?h/2:1;
  }
  return bytes;
}
int main(){
  for(unsigned block:{8u,16u}){
    const auto source=MakeDDS(32,16,6,block);
    const auto pc=MakeDDS(8,4,3,block);
    dds::Info original{},selected{};
    assert(dds::Parse(pc.data(),pc.size(),original));
    std::vector<uint8_t> out;
    assert(LimitReplacementMips(source,original,64,64,0,false,out,selected));
    assert(out.empty() && selected.width==32);
    assert(LimitReplacementMips(source,original,64,64,16,false,out,selected));
    assert(selected.width==16 && selected.height==8 && selected.levels==5);
    assert(dds::U32(out.data()+20)==8*block);
    assert(std::equal(out.begin()+128,out.end(),source.begin()+128+32*block,source.end()));
    assert(LimitReplacementMips(source,original,16,8,0,false,out,selected));
    assert(!LimitReplacementMips(source,original,8,4,0,false,out,selected));
    assert(LimitReplacementMips(source,original,8,4,0,true,out,selected));
    assert(selected.width==8 && selected.levels==4);
    assert(!LimitReplacementMips(source,original,4,4,0,true,out,selected));
    assert(!LimitReplacementMips(source,original,0,64,0,true,out,selected));
    auto bad=source;bad.pop_back();
    assert(!LimitReplacementMips(bad,original,16,8,0,true,out,selected));
    const auto shortChain=MakeDDS(32,16,3,block);
    assert(!LimitReplacementMips(shortChain,original,16,8,0,false,out,selected));
  }
}
