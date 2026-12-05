#include "Sm3AuthoredSourceSigns.h"
#include <cassert>
#include <fstream>
#include <iterator>
using namespace hulkpc::sm3;
int main(int argc,char** argv){
    AuthoredSourceSigns signs;
    std::vector<uint8_t> b(AuthoredSignBytes);
    assert(signs.Empty()&&!signs.Parse(b));
    auto set=[&](size_t p,uint32_t v){for(unsigned j=0;j<4;++j)b[p+j]=uint8_t(v>>(8*j));};
    std::memcpy(b.data(),"HSM3SGN2",8);set(8,2);set(12,6669);
    for(unsigned i=0;i<6669;++i){
        set(16+8*i,i+1);set(20+8*i,i<2756?0:i<6653?1:2);
    }
    assert(signs.Parse(b)&&!signs.Empty());
    WorldSourceSign mode=WorldSourceSign::Signed;
    assert(signs.Sign(2756,mode)&&mode==WorldSourceSign::Linear);
    assert(signs.Sign(2757,mode)&&mode==WorldSourceSign::Pwl);
    assert(signs.Sign(6654,mode)&&mode==WorldSourceSign::Signed);
    assert(!signs.Sign(0,mode)&&!signs.Sign(6670,mode));
    set(24,1);assert(!signs.Parse(b)&&signs.Sign(2756,mode)&&mode==WorldSourceSign::Linear);
    set(24,2);set(20,3);assert(!signs.Parse(b));set(20,0);
    b.pop_back();assert(!signs.Parse(b));
    if(argc==1)return 0;
    assert(argc==2);
    std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::vector<uint8_t> raw{std::istreambuf_iterator<char>(f),{}};
    assert(signs.Parse(raw));
    for(size_t at=16;at<raw.size();at+=8){
        auto u=[&](size_t p){return uint32_t(raw[p])|uint32_t(raw[p+1])<<8|uint32_t(raw[p+2])<<16|uint32_t(raw[p+3])<<24;};
        assert(signs.Sign(u(at),mode)&&uint32_t(mode)==u(at+4));
    }
}
