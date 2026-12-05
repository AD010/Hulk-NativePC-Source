#include "Sm3OriginalViewScreen.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace hulkpc::sm3;
struct Snapshot {
    std::array<std::array<uint32_t,4>,83> slots{};
    std::array<uint8_t,83> valid{};
    bool operator==(const Snapshot&)const noexcept=default;
};
static uint32_t word(std::istream& f){
    unsigned char b[4]{};f.read(reinterpret_cast<char*>(b),4);assert(f);
    return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;
}
int main(int argc,char** argv){
    OriginalViewScreen s{};
    assert(!BuildOriginalViewScreen(0,1,0,s));
    assert(!BuildOriginalViewScreen(1,0,1,s));
    assert(!BuildOriginalViewScreen(8193,1,0,s));
    assert(!BuildOriginalViewScreen(1,8193,1,s));
    assert(BuildOriginalViewScreen(1,1,0,s));
    assert((s.uv==std::array<uint32_t,4>{0x3f800000,0x3f800000,0x3f000000,0x3f000000}));
    if(argc==1)return 0;
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    const auto n=word(f);assert(n==10000);
    unsigned rejects=0;
    for(unsigned i=0;i<n;++i){
        auto w=word(f),h=word(f),mode=word(f);assert(mode<=255);
        OriginalViewScreen expected;
        for(auto& v:expected.uv)v=word(f);
        for(auto& v:expected.msaa)v=word(f);
        assert(BuildOriginalViewScreen(w,h,static_cast<uint8_t>(mode),s)&&s==expected);
        Snapshot first{},second{},out{};
        first.valid.fill(1);first.slots[18]=expected.uv;first.slots[19]=expected.msaa;
        second=first;out.valid[3]=1;out.slots[3][0]=42;
        assert(WitnessOriginalViewScreen(first,second,w,h,static_cast<uint8_t>(mode),out));
        for(unsigned j=0;j<83;++j)assert(bool(out.valid[j])==(j==3||j==18||j==19));
        assert(out.slots[3][0]==42&&out.slots[18]==expected.uv&&out.slots[19]==expected.msaa);
        const auto saved=out;
        for(unsigned j:{18u,19u})for(unsigned k=0;k<4;++k){
            second.slots[j][k]^=1;
            assert(!WitnessOriginalViewScreen(first,second,w,h,static_cast<uint8_t>(mode),out)&&out==saved);
            second.slots[j][k]^=1;++rejects;
        }
        for(unsigned j:{18u,19u}){
            first.valid[j]=0;
            assert(!WitnessOriginalViewScreen(first,second,w,h,static_cast<uint8_t>(mode),out)&&out==saved);
            first.valid[j]=1;++rejects;
        }
    }
    assert(f.peek()==std::char_traits<char>::eof());
    std::cout<<n<<" original PPC instruction comparisons, "<<rejects<<" invalid witness rejections\n";
}
