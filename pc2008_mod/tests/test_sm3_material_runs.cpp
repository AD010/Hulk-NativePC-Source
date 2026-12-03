#include "Sm3MaterialRuns.h"
#include <fstream>
#include <iostream>
#include <iterator>

using namespace hulkpc::sm3;
struct Inputs {
    std::array<std::array<float,4>,256> vs{},ps{};
    std::bitset<256> vsValid,psValid;
};
#define CHECK(x) do { if(!(x)){std::cerr<<"check failed at "<<__LINE__<<"\n";return 1;} } while(false)

int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream f(argv[1],std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)),{});
    MaterialRuns t;CHECK(t.Parse(b));CHECK(t.PassCount()==2597&&t.RunCount()==27132);
    auto u=[&](size_t p){return uint32_t(b[p])|(uint32_t(b[p+1])<<8)|(uint32_t(b[p+2])<<16)|(uint32_t(b[p+3])<<24);};
    unsigned nfloat=0,nother=0,missing=0;
    CHECK(t.Matches([&](uint32_t e,uint32_t o){return t.Find(e,o)!=nullptr;}));
    CHECK(!t.Matches([](uint32_t,uint32_t){return false;}));
    for(unsigned j=0;j<t.PassCount();++j){
        size_t at=20+j*28;auto effect=u(at),ord=u(at+4);auto p=t.Find(effect,ord);CHECK(p);
        std::array<std::vector<RawMaterialSlot>,4> values;
        std::array<std::vector<uint8_t>,4> valid;
        std::array<MaterialBlock,4> blocks;
        for(unsigned group=0;group<4;++group){
            unsigned n=group==3?1:p->slots[group];values[group].resize(n);valid[group].assign(n,1);
            for(unsigned k=0;k<n;++k)for(unsigned lane=0;lane<4;++lane)
                values[group][k][lane]=0x3f000000u|(group<<20)|(k<<2)|lane;
            blocks[group]={values[group],valid[group]};
        }
        Inputs in;CHECK(ApplyMaterialFloats(t,effect,ord,blocks,in));
        std::bitset<256> vs,ps;
        bool checked=false;
        for(auto r:t.Runs(*p)){
            if(r.registerSet!=2){++nother;continue;}
            ++nfloat;
            auto& bank=r.stage==1?in.vs:in.ps;auto& mask=r.stage==1?vs:ps;
            for(unsigned i=0;i<r.count;++i){
                CHECK(!std::memcmp(bank[r.reg+i].data(),values[r.group][r.slot+i].data(),16));
                mask.set(r.reg+i);
            }
            if(!checked){
                valid[r.group][r.slot]=0;Inputs untouched;untouched.vsValid.set(255);
                auto original=untouched;
                CHECK(!ApplyMaterialFloats(t,effect,ord,blocks,untouched));
                CHECK(untouched.vs==original.vs&&untouched.ps==original.ps&&
                      untouched.vsValid==original.vsValid&&untouched.psValid==original.psValid);
                valid[r.group][r.slot]=1;checked=true;++missing;
            }
        }
        CHECK(vs==in.vsValid&&ps==in.psValid);
    }
    CHECK(nfloat==22706&&nother==4426&&missing==2591);
    for(auto at:{size_t(0),size_t(12),size_t(20+8),size_t(20+2597*28),size_t(20+2597*28+12)}){
        b[at]^=0xff;CHECK(!t.Parse(b));b[at]^=0xff;CHECK(t.PassCount()==2597);
    }
    CHECK(!t.Parse(std::span<const uint8_t>(b).first(b.size()-1)));
    std::cout<<"passes=2597 float_runs="<<nfloat<<" other="<<nother<<" missing_input_cases="<<missing<<" corruptions=6\n";
}
