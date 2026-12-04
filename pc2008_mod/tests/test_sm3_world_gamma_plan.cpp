#include "Sm3WorldGammaPlan.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <iostream>
#include <set>
using namespace hulkpc::sm3;
static std::vector<uint8_t> bytes(const char* p){
    std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char** argv){
    WorldGammaPlan plan;
    assert(!plan.Parse({},{}));
    if(argc==1)return 0;
    assert(argc==3);
    auto sign=bytes(argv[1]),data=bytes(argv[2]);
    assert(plan.Parse(sign,data));
    assert(plan.Rows().size()==20312);
    unsigned external=0;std::set<std::tuple<uint32_t,uint32_t,uint16_t,uint16_t>> variants;
    for(const auto& row:plan.Rows()){
        WorldExternalSigns live;WorldResolvedSigns resolved;
        live.known=row.external;
        assert(plan.Resolve(row.effect,row.ordinal,row.key,live,resolved));
        assert(resolved.gamma==row.gamma&&resolved.signedSource==row.signedSource);
        if(row.external[0]||row.external[1]){
            ++external;
            WorldExternalSigns missing;
            assert(!plan.Resolve(row.effect,row.ordinal,row.key,missing,resolved));
            live.gamma=row.external;
            assert(plan.Resolve(row.effect,row.ordinal,row.key,live,resolved));
        }
        for(unsigned i=0;i<2;++i){
            unsigned mask=row.external[i],subset=mask;
            for(;;){
                const auto g=uint16_t(row.gamma[i]|subset);
                if(g)variants.emplace(row.effect,row.ordinal,uint16_t(i+1),g);
                if(!subset)break;
                subset=(subset-1)&mask;
            }
        }
    }
    assert(variants.size()==49);
    assert(external>0);
    auto broken=data;broken[16+12]=0xff;broken[16+13]=0xff;
    assert(!plan.Parse(sign,broken));assert(plan.Rows().size()==20312);
    broken=sign;broken[20]=3;assert(!plan.Parse(broken,data));
    auto shortened=data;shortened.pop_back();assert(!plan.Parse(sign,shortened));
    std::cout<<"world gamma rows "<<plan.Rows().size()<<" variants "<<variants.size()<<" external "<<external<<"\n";
}
