#include "Sm3AuthoredTextureCatalog.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace hulkpc::sm3;
int main(int argc,char** argv){
    AuthoredTextureCatalog c;assert(!c.Parse({},0));
    AuthoredTextureRecord cube{{1,0,128+6*64,0x35545844u,8,8,1,{}},6};
    std::array<WorldMip,14> mips{};assert(AuthoredTextureLayout(cube,mips));
    assert(mips[0].rowBytes==32&&mips[0].rows==2);
    cube.texture.bytes--;assert(!AuthoredTextureLayout(cube,mips));cube.texture.bytes++;
    // Six distinct faces, padded native pitches, corruption and source bounds.
    std::vector<uint8_t> payload(cube.texture.bytes);
    for(unsigned face=0;face<6;++face)for(unsigned j=0;j<64;++j)
        payload[128+face*64+j]=static_cast<uint8_t>(face*31+j);
    assert(AuthoredTextureLayout(cube,mips));
    for(unsigned face=0;face<6;++face){
        auto m=mips[0];m.offset+=face*64;
        std::array<uint8_t,80> locked{};locked.fill(0xa5);
        assert(CopyWorldMip(payload,m,locked.data(),40));
        assert(EqualWorldMip(payload,m,locked.data(),40));
        locked[32]^=1;assert(EqualWorldMip(payload,m,locked.data(),40)); // padding
        locked[40]^=1;assert(!EqualWorldMip(payload,m,locked.data(),40));
        assert(!EqualWorldMip(payload,m,locked.data(),31));
        assert(!EqualWorldMip(payload,m,nullptr,40));
        m.offset=payload.size();assert(!EqualWorldMip(payload,m,locked.data(),40));
    }
    cube.faces=5;assert(!AuthoredTextureLayout(cube,mips));
    if(argc==1)return 0;
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::vector<uint8_t> dir(AuthoredTextureDirectoryBytes);assert(f.read(reinterpret_cast<char*>(dir.data()),dir.size()));
    f.seekg(0,std::ios::end);assert(uint64_t(f.tellg())==AuthoredTextureBankBytes);
    assert(c.Parse(dir,AuthoredTextureBankBytes));
    unsigned count=0,cubes=0;
    for(const auto& r:c.Rows()){
        const auto& t=r.texture;assert(c.Find(t.id)==&r);
        std::vector<uint8_t> d(t.bytes);f.seekg(t.offset);assert(f.read(reinterpret_cast<char*>(d.data()),d.size()));
        assert(ValidateAuthoredDds(r,d,mips));++count;cubes+=r.faces==6;
    }
    assert(count==5341&&cubes==11);
    dir[20]^=1;assert(!c.Parse(dir,AuthoredTextureBankBytes)&&c.Rows().size()==5341);
    dir[20]^=1;dir.pop_back();assert(!c.Parse(dir,AuthoredTextureBankBytes));
    std::cout<<count<<" DDS layouts ("<<cubes<<" cubes) passed\n";
}
