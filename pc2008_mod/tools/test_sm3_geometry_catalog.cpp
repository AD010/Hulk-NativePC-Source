#include "Sm3GeometryCatalog.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <openssl/sha.h>
using namespace hulkpc::sm3;
int main(int argc,char** argv){
    assert(argc==3);std::ifstream dir(argv[1],std::ios::binary),bank(argv[2],std::ios::binary);
    assert(dir&&bank);std::vector<uint8_t> b(GeometryCatalogBytes);
    assert(dir.read(reinterpret_cast<char*>(b.data()),b.size()));assert(dir.peek()==EOF);
    bank.seekg(0,std::ios::end);assert(uint64_t(bank.tellg())==GeometryBankBytes);bank.seekg(0);
    GeometryCatalog c;assert(c.Parse(b,GeometryBankBytes));
    unsigned n=0;uint64_t vertices=0,indices=0;
    for(const auto& row:c.Rows()){
        assert(c.Find(row.model,row.group,row.mesh)==&row);
        std::vector<uint8_t> payload(row.bytes);assert(uint64_t(bank.tellg())==row.offset);
        assert(bank.read(reinterpret_cast<char*>(payload.data()),payload.size()));
        std::array<uint8_t,32> hash{};SHA256(payload.data(),payload.size(),hash.data());assert(hash==row.payload);
        GeometryView g;assert(MatchesGeometryRecord(row,payload,g));
        if(!n){auto wrong=row;++wrong.sourceOffset;assert(!MatchesGeometryRecord(wrong,payload,g));assert(!MatchesGeometryRecord(row,std::span<const uint8_t>(payload).first(payload.size()-1),g));}
        ++n;vertices+=row.vertices;indices+=row.indices;
    }
    assert(bank.peek()==EOF&&n==17143&&vertices==2523469&&indices==5816121);
    const auto first=c.Rows().front().Key();b[24+48]^=1;assert(!c.Parse(b,GeometryBankBytes)&&c.Rows().front().Key()==first);b[24+48]^=1;
    b[24+44]=32;assert(!c.Parse(b,GeometryBankBytes));b[24+44]=0;
    assert(!c.Parse(std::span<const uint8_t>(b).first(b.size()-1),GeometryBankBytes));
    assert(!c.Find(0,0,0));std::cout<<n<<" source geometry records verified; vertices="<<vertices<<" indices="<<indices<<'\n';
}
