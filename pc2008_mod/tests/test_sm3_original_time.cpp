#include "Sm3OriginalTime.h"
#include <bitset>
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
#include <span>
#include <string_view>
using namespace hulkpc::sm3;
struct Snapshot {
    std::array<std::array<uint32_t,4>,83> slots{};
    std::array<uint8_t,83> valid{};
    bool operator==(const Snapshot&)const noexcept=default;
};
struct Run {uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
struct Block {std::span<const std::array<uint32_t,4>> slots;std::span<const uint8_t> valid;};
struct Inputs {
    std::array<std::array<float,4>,256> vs{},ps{};
    std::bitset<256> vsValid,psValid;
};
struct Partial {std::array<uint8_t,256> vs{},ps{};};
static uint32_t word(std::istream& f){
    unsigned char b[4]{};f.read(reinterpret_cast<char*>(b),4);assert(f);
    return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;
}
int main(int argc,char** argv){
    Snapshot a{},b{},w{};
    a.valid[17]=1;a.slots[17]={0x41200000,0xdeadbeef,0xdeadbeef,0xdeadbeef};b=a;
    const auto original=w;
    assert(!WitnessOriginalTime(a,b,0,OriginalTimeEncoding,w)&&w==original);
    assert(!WitnessOriginalTime(a,b,OriginalTimeEncoding,0,w)&&w==original);
    b.slots[17][0]^=1;
    assert(!WitnessOriginalTime(a,b,OriginalTimeEncoding,OriginalTimeEncoding,w)&&w==original);
    b=a;b.valid[17]=0;
    assert(!WitnessOriginalTime(a,b,OriginalTimeEncoding,OriginalTimeEncoding,w)&&w==original);
    b=a;a.slots[17][0]=b.slots[17][0]=0x7f800000;
    assert(!WitnessOriginalTime(a,b,OriginalTimeEncoding,OriginalTimeEncoding,w)&&w==original);
    a.slots[17][0]=b.slots[17][0]=0x41200000;b.slots[17][1]=0;
    assert(WitnessOriginalTime(a,b,OriginalTimeEncoding,OriginalTimeEncoding,w));
    assert(w.slots[17][0]==0x41200000&&!w.valid[17]&&w.slots[17][1]==0);
    const Run good{1,2,0,17,12,1,OriginalTimeName};
    Inputs in;Partial partial;
    assert(ApplyOriginalTimeRuns(std::vector<Run>{good},Block{w.slots,w.valid},in,partial));
    assert(partial.vs[12]==1&&!in.vsValid.test(12)&&in.vs[12][0]==10.0f&&in.vs[12][1]==0);
    auto bad=good;bad.nameCrc^=1;
    assert(!ApplyOriginalTimeRuns(std::vector<Run>{bad},Block{w.slots,w.valid},in,partial));
    assert(!ApplyOriginalTimeRuns(std::vector<Run>{good},Block{w.slots,w.valid},in,partial));
    if(argc==1)return 0;
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    char magic[8];f.read(magic,8);assert(std::string_view(magic,8)=="HSM3MAT1");
    assert(word(f)==1);const auto n=word(f),nr=word(f);assert(n==2597&&nr==27132);
    struct Pass{uint32_t first,count;};
    std::vector<Pass> passes;
    for(unsigned i=0;i<n;++i){for(unsigned j=0;j<5;++j)word(f);auto first=word(f),count=word(f);assert(first<=nr&&count<=nr-first);passes.push_back({first,count});}
    std::vector<Run> runs;
    for(unsigned i=0;i<nr;++i)runs.push_back({word(f),word(f),word(f),word(f),word(f),word(f),word(f)});
    assert(f.peek()==std::char_traits<char>::eof());
    unsigned oldMissing=0,newMissing=0,admitted=0,timeRuns=0,timePasses=0;
    for(const auto& p:passes){
        Snapshot globals=w;
        for(unsigned s:{0u,1u,3u,4u,5u,6u,7u,8u,9u,10u,11u,12u,13u,14u,15u,16u,18u,19u,30u,31u})globals.valid[s]=1;
        auto rs=std::span<const Run>(runs).subspan(p.first,p.count);
        const bool old=SourceGlobalFloatsCoveredWithTime(rs,globals,false);
        const bool next=SourceGlobalFloatsCoveredWithTime(rs,globals,true);
        oldMissing+=!old;newMissing+=!next;admitted+=!old&&next;
        unsigned count=0;
        for(const auto& r:rs)if(r.group==0&&r.registerSet==2&&r.slot==17){assert(IsOriginalTimeRun(r));++count;}
        if(!count)continue;
        timeRuns+=count;++timePasses;
        Inputs inputs;Partial widths;
        assert(ApplyOriginalTimeRuns(rs,Block{globals.slots,globals.valid},inputs,widths));
        unsigned marked=0;
        for(unsigned i=0;i<256;++i){marked+=widths.vs[i]!=0;marked+=widths.ps[i]!=0;}
        assert(marked==count);
        for(const auto& r:rs)if(IsOriginalTimeRun(r)){
            auto& lane=r.stage==1?inputs.vs[r.reg]:inputs.ps[r.reg];
            auto& mask=r.stage==1?inputs.vsValid:inputs.psValid;
            assert(lane[0]==10.0f&&!mask.test(r.reg));
        }
    }
    assert(oldMissing==129&&newMissing==22&&admitted==107&&timeRuns==115&&timePasses==107);
    std::cout<<n<<" passes; "<<timeRuns<<" time routes; "<<oldMissing<<" -> "<<newMissing<<" static missing passes\n";
}
