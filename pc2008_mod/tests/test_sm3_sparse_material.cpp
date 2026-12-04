#include "Sm3MaterialRuns.h"
#include "Sm3WorldPassNeeds.h"
#include "Sm3FloatReads.h"
#include <cassert>
#include <bit>
#include <fstream>
#include <iterator>
#include <iostream>
using namespace hulkpc::sm3;
struct Inputs {
    std::array<std::array<float,4>,256> vs{},ps{};
    std::bitset<256> vsValid,psValid;
    bool operator==(const Inputs&)const=default;
};
int main(int argc,char** argv){
    MaterialPass p{{83,10,34},0,4};
    const std::array<MaterialRun,4> runs{{{1,2,0,3,10,3,1},
        {2,2,1,1,5,2,2},{2,2,2,4,20,2,3},{2,3,1,6,0,1,4}}};
    std::array<RawMaterialSlot,83> g{};
    std::array<uint8_t,83> gv{};
    std::array<RawMaterialSlot,10> m{};
    std::array<uint8_t,10> mv{};
    std::array<MaterialBlock,4> b{{{g,gv},{m,mv},{},{}}};
    gv[4]=1;g[4][0]=0x3f800000;mv[1]=1;m[1][0]=0x40000000;
    Inputs x;x.vsValid.set();x.psValid.set();
    assert(CopyAvailableMaterialFloats(p,runs,b,x));
    assert(!x.vsValid[10]&&x.vsValid[11]&&!x.vsValid[12]&&x.vsValid[13]);
    assert(x.psValid[5]&&!x.psValid[6]&&!x.psValid[20]&&!x.psValid[21]&&x.psValid[22]);
    assert(std::bit_cast<uint32_t>(x.vs[11][0])==g[4][0]&&std::bit_cast<uint32_t>(x.ps[5][0])==m[1][0]);
    // The native bytecode requires only logical slot 11 after projection.
    Sm3FloatReads uses;uses.direct.set(31);
    unsigned required=0;
    assert(ForEachSm3FloatSpan(uses,true,30,3,10,[&](unsigned,unsigned n,unsigned source){
        assert(n==1&&source==11&&x.vsValid[source]);++required;
    })&&required==1);
    uses.direct.set(32);required=0;bool all=true;
    assert(ForEachSm3FloatSpan(uses,true,30,3,10,[&](unsigned,unsigned n,unsigned source){
        for(unsigned i=0;i<n;++i){all=all&&x.vsValid[source+i];++required;}
    })&&required==2&&!all);
    const auto previous=x;
    mv[1]=2;assert(!CopyAvailableMaterialFloats(p,runs,b,x)&&x==previous);mv[1]=1;
    b[1].valid=b[1].valid.first(9);assert(!CopyAvailableMaterialFloats(p,runs,b,x)&&x==previous);
    b[1]={m,mv};auto bad=runs;bad[1].stage=1;bad[1].reg=11;
    assert(!CopyAvailableMaterialFloats(p,bad,b,x)&&x==previous);
    assert(CopyAvailableMaterialFloats(p,runs,std::array<MaterialBlock,4>{},x));
    assert(!x.vsValid[11]&&!x.psValid[5]&&x.vsValid[13]);
    WorldMaterialWire metal{0x4d82b383,0x37363679,1,{10,11,12,13},{1,2,3,4,5},5,10,6};
    WorldPassNeeds needs{};needs.materialFloats=2;
    assert(!ValidateWorldPassFloats(metal,needs,MaterialBlock{}));
    assert(ValidateWorldPassFloats(metal,needs,MaterialBlock{},true));
    m[1][0]=4;assert(ValidateWorldPassFloats(metal,needs,b[1],true));
    m[1][0]=5;assert(!ValidateWorldPassFloats(metal,needs,b[1],true));
    if(argc==1)return 0;
    assert(argc==2);
    std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)),{});
    MaterialRuns table;assert(table.Parse(raw));
    unsigned passes=0;uint64_t cleared=0;
    auto u=[&](size_t at){return uint32_t(raw[at])|uint32_t(raw[at+1])<<8|
        uint32_t(raw[at+2])<<16|uint32_t(raw[at+3])<<24;};
    for(unsigned j=0;j<table.PassCount();++j){
        const auto e=u(20+28*j),o=u(24+28*j);const auto* row=table.Find(e,o);assert(row);
        Inputs seed;seed.vsValid.set();seed.psValid.set();
        assert(ApplyAvailableMaterialFloats(table,e,o,std::array<MaterialBlock,4>{},seed));
        for(const auto& r:table.Runs(*row))if(r.registerSet==2)
            for(unsigned i=0;i<r.count;++i){assert(!(r.stage==1?seed.vsValid:seed.psValid)[r.reg+i]);++cleared;}
        ++passes;
    }
    std::cout<<"Sparse source passes="<<passes<<" absent slots invalidated="<<cleared<<"\n";
    assert(passes==2597&&cleared>0);
}
