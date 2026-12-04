#include "Sm3DrawSites.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
using namespace hulkpc::sm3::originaldraw;
int main(int argc,char** argv){
    assert(VerifyDrawSites());
    for(const auto& site:DrawSites){
        for(uint32_t target:{0x00100000u,0xf0000000u}){
            std::array<uint8_t,8> patch{};
            assert(BuildDrawPatch(site,target,patch));
            assert(RelativeTarget(site.block+site.offset,patch.data()+site.offset)==target);
            for(size_t i=0;i<8;++i)if(i<site.offset||i>=site.offset+5u)assert(patch[i]==site.original[i]);
        }
        auto invalid=site;invalid.block++;std::array<uint8_t,8> patch{};assert(!BuildDrawPatch(invalid,1,patch));
        invalid=site;invalid.offset=4;assert(!BuildDrawPatch(invalid,1,patch));
    }
    if(argc==2){ // optional private original PE, never a repository dependency
        std::ifstream f(argv[1],std::ios::binary);std::vector<uint8_t> pe{std::istreambuf_iterator<char>(f),{}};
        assert(pe.size()==4709888);assert(pe[0]=='M'&&pe[1]=='Z');
        for(size_t i=0;i<DrawSites.size();++i){
            const auto& s=DrawSites[i];
            assert(!std::memcmp(pe.data()+s.block-0x400e00u,s.original.data(),8));
            assert(!std::memcmp(pe.data()+s.material-8u-0x400e00u,DrawPairBytes[i].data(),32));
        }
    }
}
