#include "Sm3GlobalDrawWitness.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
using namespace hulkpc::sm3;
struct Snapshot {
    std::array<std::array<uint32_t,4>,83> slots{};
    std::array<uint8_t,83> valid{};
    bool operator==(const Snapshot&)const noexcept=default;
};
struct Route {uint32_t stage,kind,group,slot,reg,count;};
struct SourceRun {uint32_t registerSet,group,slot,count;};
static uint32_t word(std::istream& f){
    unsigned char b[4]{};f.read(reinterpret_cast<char*>(b),4);assert(f);
    return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;
}
int main(int argc,char** argv){
    Snapshot raw{},out{};
    for(unsigned i=0;i<83;++i){
        raw.slots[i]={0x3f800000u+i,0x40000000u+i,0x40400000u+i,0x40800000u+i};
        raw.valid[i]=i<69;
    }
    auto reject=[](unsigned,unsigned,std::array<uint32_t,4>&){return false;};
    assert(WitnessOriginalGlobalFloats(raw,std::vector<Route>{},reject,out));
    for(auto v:out.valid)assert(!v);
    auto saved=out;
    const Route invalid[]={{0,0,0,3,0,1},{1,0,0,3,256,1},{2,0,0,3,223,2},
                           {1,0,3,3,0,1},{1,0,0,69,0,1},{1,0,0,3,0,0},
                           {1,0,0,20,0,1}};
    for(auto r:invalid)assert(!WitnessOriginalGlobalFloats(raw,std::vector<Route>{r},reject,out)&&out==saved);
    assert(!WitnessOriginalGlobalFloats(raw,std::vector<Route>{{1,0,0,3,1,1}},reject,out)&&out==saved);
    auto reader=[&](unsigned,unsigned,std::array<uint32_t,4>& bits){bits=raw.slots[3];return true;};
    assert(!WitnessOriginalGlobalFloats(raw,std::vector<Route>{{1,0,0,3,1,1},{1,0,1,0,1,1}},reader,out)&&out==saved);
    assert(!WitnessOriginalGlobalFloats(raw,std::vector<Route>{{1,0,0,4,1,1}},reader,out)&&out==saved);
    assert(WitnessOriginalGlobalFloats(raw,std::vector<Route>{{1,0,0,3,1,1}},reader,out));
    assert(out.valid[3]&&!out.valid[4]);
    assert(SourceGlobalFloatsCovered(std::vector<SourceRun>{{2,0,3,1}},out));
    assert(!SourceGlobalFloatsCovered(std::vector<SourceRun>{{2,0,3,2}},out));
    assert(!SourceGlobalFloatsCovered(std::vector<SourceRun>{{2,0,69,1}},out));
    if(argc==1)return 0;
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    assert(word(f)==98);
    unsigned nGlobal=0,all=0,mismatch=0;std::bitset<83> unionSlots{};
    for(unsigned i=0;i<98;++i){
        const auto effect=word(f),ordinal=word(f),n=word(f);
        assert(effect&&ordinal<256&&n<100);
        std::vector<Route> routes;
        std::array<std::array<int,256>,2> mapping{};
        for(auto& row:mapping)row.fill(-1);
        for(unsigned j=0;j<n;++j){
            Route r{word(f),word(f),word(f),word(f),word(f),word(f)};
            routes.push_back(r);++all;
            if(r.kind!=0||r.group!=0)continue;
            ++nGlobal;
            for(unsigned k=0;k<r.count;++k){
                assert(r.stage>=1&&r.stage<=2&&r.reg+k<256&&r.slot+k<69);
                assert(mapping[r.stage-1][r.reg+k]<0);
                mapping[r.stage-1][r.reg+k]=int(r.slot+k);
            }
        }
        auto bound=[&](unsigned stage,unsigned reg,std::array<uint32_t,4>& bits){
            const int slot=mapping[stage-1][reg];if(slot<0)return false;
            bits=raw.slots[unsigned(slot)];return true;
        };
        assert(WitnessOriginalGlobalFloats(raw,routes,bound,out));
        std::bitset<83> expected{};
        for(const auto& row:mapping)for(int slot:row)if(slot>=0)expected.set(unsigned(slot));
        for(unsigned k=0;k<83;++k)assert(bool(out.valid[k])==expected.test(k));
        unionSlots|=expected;
        saved=out;
        for(unsigned stage=1;stage<=2;++stage)for(unsigned reg=0;reg<256;++reg){
            if(mapping[stage-1][reg]<0)continue;
            auto corrupt=[&](unsigned s,unsigned r,std::array<uint32_t,4>& bits){
                if(!bound(s,r,bits))return false;
                if(s==stage&&r==reg)bits[2]^=1;
                return true;
            };
            assert(!WitnessOriginalGlobalFloats(raw,routes,corrupt,out)&&out==saved);++mismatch;
        }
    }
    assert(f.peek()==std::char_traits<char>::eof()&&all==419&&nGlobal==210&&unionSlots.count()==16);
    for(unsigned i=0;i<83;++i)assert(unionSlots.test(i)==OriginalPcGlobalFloatSlot(i));
    std::cout<<"98 original PC passes, "<<all<<" routes, "<<nGlobal<<" global runs, "
             <<mismatch<<" per-register mismatch rejections, 16 source slots\n";
}
