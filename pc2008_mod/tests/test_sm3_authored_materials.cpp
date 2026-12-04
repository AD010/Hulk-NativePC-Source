#include "Sm3AuthoredMaterialCatalog.h"
#include <cassert>
#include <fstream>
#include <iterator>
using namespace hulkpc::sm3;
int main(int argc,char** argv){
    AuthoredMaterialCatalog bank;
    std::vector<uint8_t> invalid(16);
    assert(!bank.Parse(invalid)&&bank.Rows().empty());
    AuthoredMaterialRecord record;
    record.fields.push_back({3,0,1,42,0x220403,{0x3f800000,0,0,0}});
    assert(record.Find(3)&&record.Find(3)->words[0]==0x3f800000&&!record.Find(4));
    if(argc==1)return 0;
    assert(argc==2);
    std::ifstream f(argv[1],std::ios::binary);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(f),{}};
    assert(bank.Parse(bytes)&&bank.Rows().size()==11622);
    const auto& first=bank.Rows().front();
    assert(bank.Find(first.model,first.ordinal)==&first);
    assert(!bank.Find(first.model,1024));
    for(const auto& r:bank.Rows()){
        assert(bank.Find(r.model,r.ordinal)==&r);
        for(const auto& p:r.fields)assert(r.Find(p.slot)==&p);
    }
    const size_t positions[]={0,12,16+16,16+32,bytes.size()-1};
    for(size_t p:positions){
        bytes[p]^=1;
        assert(!bank.Parse(bytes)&&bank.Rows().size()==11622);
        bytes[p]^=1;
    }
    bytes.pop_back();
    assert(!bank.Parse(bytes)&&bank.Rows().size()==11622);
}
