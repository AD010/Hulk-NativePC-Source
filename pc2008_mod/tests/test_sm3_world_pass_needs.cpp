#include "Sm3WorldPassNeeds.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <tuple>
#include <vector>

using namespace hulkpc::sm3;
struct Run {uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
struct Pass {std::array<uint32_t,3> slots;std::vector<Run> runs;};
struct Table {
    std::map<std::pair<uint32_t,uint32_t>,Pass> p;
    const Pass* Find(uint32_t e,uint32_t o)const {
        auto i=p.find({e,o});return i==p.end()?nullptr:&i->second;
    }
    const auto& Runs(const Pass& v)const{return v.runs;}
};
struct Block {std::span<const std::array<uint32_t,4>> slots;std::span<const uint8_t> valid;};
struct Texture {uintptr_t texture{};bool valid{};};
static uint32_t u(const std::vector<uint8_t>& b,size_t i) {
    assert(i+4<=b.size());return uint32_t(b[i])|uint32_t(b[i+1])<<8|uint32_t(b[i+2])<<16|uint32_t(b[i+3])<<24;
}
static std::vector<uint8_t> read(const char* p) {
    std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};
}
static void verify(const WorldMaterialWire& m,const WorldPassNeeds& needs) {
    std::array<std::array<uint32_t,4>,10> slots{};
    std::array<uint8_t,10> valid{};
    bool metal=m.classId==0x4d82b383;
    unsigned k=metal?1:0;
    if(metal)for(unsigned j=0;j<3;++j)slots[0][j]=m.authoredBits[j];
    slots[k][0]=m.authoredBits[metal?3:0];
    slots[k+1][0]=m.authoredBits[metal?4:1];
    for(unsigned i=0;i<m.materialSlots;++i)valid[i]=(needs.materialFloats>>i)&1;
    Block b{std::span(slots).first(m.materialSlots),std::span(valid).first(m.materialSlots)};
    assert(ValidateWorldPassFloats(m,needs,b));
    assert(ValidateWorldPassFloats(m,needs,Block{})==!needs.materialFloats);
    for(unsigned i=0;i<m.firstTextureSlot;++i)if(needs.materialFloats&(1u<<i)){
        valid[i]=0;assert(!ValidateWorldPassFloats(m,needs,b));valid[i]=1;
    }
    for(unsigned i=0;i<k+2;++i)if(needs.materialFloats&(1u<<i)){
        slots[i][0]^=1;assert(!ValidateWorldPassFloats(m,needs,b));slots[i][0]^=1;
    }
    std::array<WorldTextureWitness<Texture>,4> w{};
    for(unsigned i=0;i<4;++i)if(needs.materialTextures&(1u<<i))w[i]={m.textures[i],{i+1,true}};
    std::array<Texture,10> out{};
    assert(BuildRequiredWorldTextures(m,needs,w,out));
    for(unsigned i=0;i<4;++i){
        const bool used=(needs.materialTextures&(1u<<i))!=0;
        assert(out[m.firstTextureSlot+i].valid==used);
        if(used){
            w[i].id^=1;assert(!BuildRequiredWorldTextures(m,needs,w,out));
            assert(out[m.firstTextureSlot+i].valid);w[i].id^=1;
        }
    }
}
int main(int argc,char** argv) {
    WorldMaterialWire metal{0x4d82b383,0x37363679,1,{10,11,12,13},{1,2,3,4,5},5,10,6};
    Table table;WorldPassNeeds n;
    table.p[{metal.effect,0}]={{83,10,34},{{1,2,0,7,11,4,1}}};
    assert(GetWorldPassNeeds(table,metal,0,n)&&!n.materialFloats&&!n.materialTextures&&!n.anyTextures);
    verify(metal,n);
    table.p[{metal.effect,1}]={{83,10,34},{{2,2,1,1,4,1,1},{2,3,1,8,2,1,2}}};
    assert(GetWorldPassNeeds(table,metal,1,n)&&n.materialFloats==2&&n.materialTextures==4&&n.anyTextures);
    verify(metal,n);
    table.p[{metal.effect,2}]={{83,10,34},{{2,3,1,0,1,1,1}}};
    assert(!GetWorldPassNeeds(table,metal,2,n));
    // A material slot can feed multiple stage-local samplers. Gamma follows
    // the texture identity, not its slot number or destination register.
    table.p[{metal.effect,3}]={{83,10,34},{{1,3,1,6,0,1,1},{2,3,1,6,5,1,1},
        {2,3,1,7,8,1,2},{2,3,2,4,12,1,3}}};
    assert(GetWorldPassNeeds(table,metal,3,n));
    assert(n.materialSamplers[0][0]==1&&n.materialSamplers[1][0]==32&&
           n.materialSamplers[1][1]==256&&n.externalSamplers[1]==4096);
    WorldGammaRow row{metal.effect,3,metal.materialKey,{1,32},{0,256},{1,288},{0,4096}};
    auto sign=[](uint32_t id,WorldSourceSign& mode){
        if(id==10){mode=WorldSourceSign::Pwl;return true;}
        if(id==11){mode=WorldSourceSign::Signed;return true;}
        return false;
    };
    assert(MatchesWorldGammaRoute(metal,n,3,row,sign));
    auto bad=row;bad.gamma[1]=0;assert(!MatchesWorldGammaRoute(metal,n,3,bad,sign));
    bad=row;bad.known[1]|=2;assert(!MatchesWorldGammaRoute(metal,n,3,bad,sign));
    bad=row;bad.external[1]=0;assert(!MatchesWorldGammaRoute(metal,n,3,bad,sign));
    bad=row;bad.signedSource[1]=0;assert(!MatchesWorldGammaRoute(metal,n,3,bad,sign));
    bad=row;bad.key^=1;assert(!MatchesWorldGammaRoute(metal,n,3,bad,sign));
    auto missing=[](uint32_t,WorldSourceSign&){return false;};
    assert(!MatchesWorldGammaRoute(metal,n,3,row,missing));
    auto& runs=table.p.at({metal.effect,3}).runs;
    runs.push_back({2,3,0,0,5,1,1});assert(!GetWorldPassNeeds(table,metal,3,n));runs.pop_back();
    runs.push_back({1,3,0,0,4,1,1});assert(!GetWorldPassNeeds(table,metal,3,n));runs.pop_back();
    runs.push_back({2,3,2,34,3,1,1});assert(!GetWorldPassNeeds(table,metal,3,n));runs.pop_back();
    if(argc==1)return 0;
    assert(argc==3||argc==5);
    WorldGammaPlan plan;
    if(argc==5)assert(plan.Parse(read(argv[3]),read(argv[4])));
    auto a=read(argv[1]),b=read(argv[2]);assert(a.size()==832432&&u(a,12)==2597&&u(a,16)==27132);
    table.p.clear();unsigned passes=0,materialFree=0,noTexture=0,texCount=0;
    for(unsigned i=0;i<2597;++i){
        size_t p=20+28*i;auto e=u(a,p),o=u(a,p+4);
        if(e!=0x37363679&&e!=0xdfd34f61)continue;
        Pass v{{u(a,p+8),u(a,p+12),u(a,p+16)},{}};
        for(unsigned j=0;j<u(a,p+24);++j){
            size_t q=20+2597*28+28*(u(a,p+20)+j);
            v.runs.push_back({u(a,q),u(a,q+4),u(a,q+8),u(a,q+12),u(a,q+16),u(a,q+20),u(a,q+24)});
        }
        assert(table.p.emplace(std::pair{e,o},std::move(v)).second);
        WorldMaterialWire x=metal;
        if(e==0xdfd34f61){x.classId=0x2d7fc44c;x.effect=e;x.materialSlots=9;x.firstTextureSlot=5;}
        assert(GetWorldPassNeeds(table,x,o,n));
        ++passes;if(!n.materialFloats&&!n.materialTextures)++materialFree;
        if(!n.anyTextures)++noTexture;
        texCount+=std::popcount(n.materialTextures);
    }
    assert(passes==41&&texCount==48);
    unsigned rows=0,checks=0;
    std::set<std::tuple<uint32_t,uint32_t,uint32_t>> gammaRows;
    for(size_t at=16;at<b.size();){
        auto key=u(b,at+8),size=u(b,at+12);at+=16;
        WorldMaterialWire x;assert(at+size<=b.size()&&DecodeWorldMaterial(std::span<const uint8_t>(b).subspan(at,size),key,x));at+=size;
        for(const auto& [k,v]:table.p)if(k.first==x.effect){
            assert(GetWorldPassNeeds(table,x,k.second,n));verify(x,n);++checks;
            if(argc==5){
                const auto* r=plan.Find(x.effect,k.second,key);assert(r);
                assert(MatchesWorldGammaRoute(x,n,k.second,*r,
                    [&](uint32_t id,WorldSourceSign& mode){return plan.Sign(id,mode);}));
                gammaRows.emplace(x.effect,k.second,key);
            }
        }
        ++rows;
    }
    assert(rows==3662&&checks==2817*21+845*20);
    if(argc==5){
        assert(gammaRows.size()==20312&&gammaRows.size()==plan.Rows().size());
        std::cout<<gammaRows.size()<<" distinct source gamma routes matched across "<<checks<<" surface/pass combinations\n";
    }
    std::cout<<passes<<" passes; "<<materialFree<<" without material input; "<<noTexture
             <<" without any texture; "<<checks<<" authentic material/pass combinations verified\n";
}
