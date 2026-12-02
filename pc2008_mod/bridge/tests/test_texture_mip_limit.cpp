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
static void TestAllocationFallback(unsigned block,uint32_t format) {
  auto source=MakeDDS(64,32,7,block);
  auto pc=MakeDDS(8,4,3,block);
  for(unsigned i=0;i<4;++i)source[84+i]=pc[84+i]=uint8_t(format>>(8*i));
  dds::Info original{};
  assert(dds::Parse(pc.data(),pc.size(),original));
  std::vector<uint32_t> attempts;
  auto retry=[&](const std::vector<uint8_t>& bytes,const dds::Info& shape){
    attempts.push_back(shape.width);
    assert(bytes[128]==(shape.width==64?1:shape.width==32?2:3));
    return CandidateLoadResult::RetrySmaller;
  };
  auto run=[&](uint32_t limit,bool same,auto load){
    return TryReplacementMipCandidates(source,pc.data(),pc.size(),original,64,64,limit,same,load);
  };
  assert(run(0,false,[&](const auto& bytes,const auto& shape){
    retry(bytes,shape);
    return attempts.size()==1?CandidateLoadResult::RetrySmaller:CandidateLoadResult::Accepted;
  }));
  assert((attempts==std::vector<uint32_t>{64,32})); attempts.clear();
  assert(!run(0,false,retry));
  assert((attempts==std::vector<uint32_t>{64,32})); attempts.clear();
  assert(!run(32,false,retry));
  assert((attempts==std::vector<uint32_t>{32,16})); attempts.clear();
  assert(!run(16,false,retry));
  assert((attempts==std::vector<uint32_t>{16})); attempts.clear();
  assert(!run(4,true,retry)); assert(attempts.empty());
  assert(!run(0,false,[&](const auto&,const auto& shape){
    attempts.push_back(shape.width);return CandidateLoadResult::Rejected;
  }));
  assert((attempts==std::vector<uint32_t>{64})); attempts.clear();
  assert(!TryReplacementMipCandidates(pc,pc.data(),pc.size(),original,64,64,0,true,retry));
  assert(attempts.empty());
}
int main(){
  TestAllocationFallback(8,0x31545844u);
  TestAllocationFallback(16,0x33545844u);
  TestAllocationFallback(16,0x35545844u);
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
