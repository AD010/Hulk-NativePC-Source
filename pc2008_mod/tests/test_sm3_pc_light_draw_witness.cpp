#include "Sm3PcLightDrawWitness.h"
#include <cassert>
#include <vector>
using namespace hulkpc::sm3;
struct Source {uint32_t effect=42;std::array<std::array<uint32_t,4>,7> slots{};};
struct Run {unsigned stage,kind,group,slot,reg,count;};
struct Routes {uint32_t effect=42,ordinal=0,passes=2;std::vector<Run> rows;};
int main(){
    Source src;
    for(unsigned i=0;i<7;++i)src.slots[i]={i,i+1,i+2,i+3};
    Routes routes;routes.rows={{1,0,0,0,2,3},{1,0,2,1,20,2},{2,0,2,6,223,1}};
    auto read=[&](unsigned stage,unsigned reg,auto& v){
        if(stage==1&&reg>=20&&reg<=21){v=src.slots[reg-19];return true;}
        if(stage==2&&reg==223){v=src.slots[6];return true;}
        return false;
    };
    PcLightDrawWitness witness;
    assert(WitnessPcLightDraw(src,routes,read,witness));
    assert(witness.slots.count()==3&&witness.slots.test(1)&&witness.slots.test(2)&&witness.slots.test(6));
    assert(witness.registers[0].count()==2&&witness.registers[1].test(223));
    const auto good=witness;
    auto wrong=[&](unsigned stage,unsigned reg,auto& v){if(!read(stage,reg,v))return false;++v[3];return true;};
    assert(!WitnessPcLightDraw(src,routes,wrong,witness)&&witness.slots==good.slots&&witness.registers==good.registers);
    auto invalid=routes;invalid.effect=43;assert(!WitnessPcLightDraw(src,invalid,read,witness));
    invalid=routes;invalid.ordinal=2;assert(!WitnessPcLightDraw(src,invalid,read,witness));
    invalid=routes;invalid.rows.push_back({1,0,1,0,20,1});assert(!WitnessPcLightDraw(src,invalid,read,witness));
    invalid=routes;invalid.rows.back().count=2;assert(!WitnessPcLightDraw(src,invalid,read,witness));
    invalid=routes;invalid.rows.back().slot=7;assert(!WitnessPcLightDraw(src,invalid,read,witness));
    invalid=routes;invalid.rows.back().stage=3;assert(!WitnessPcLightDraw(src,invalid,read,witness));
    invalid=routes;invalid.rows.resize(1);assert(!WitnessPcLightDraw(src,invalid,read,witness));
    for(unsigned i=0;i<10000;++i){src.slots[1][0]=i;assert(WitnessPcLightDraw(src,routes,read,witness));}
}
