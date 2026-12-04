#include "Sm3WorldTextureCatalog.h"
#include "Sm3WorldMaterialCatalog.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
using namespace hulkpc::sm3;
static std::vector<uint8_t> read(const char* path) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);assert(f);
    auto n=f.tellg();assert(n>0);std::vector<uint8_t> b(static_cast<size_t>(n));
    f.seekg(0);assert(f.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size())));return b;
}
int main(int argc,char** argv) {
    // Synthetic extent, pitch, malformed DDS checks always run in CI.
    WorldTextureRecord tiny{1,4,144,0x31545844u,4,4,2,{}};
    std::array<WorldMip,14> m{};
    assert(WorldMipLayout(tiny,m));
    assert(m[0].rowBytes==8&&m[0].rows==1&&m[1].offset==136);
    std::vector<uint8_t> b(144,0);std::memcpy(b.data(),"DDS ",4);
    auto put=[&](size_t at,uint32_t v){for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(v>>(i*8));};
    put(4,124);put(12,4);put(16,4);put(28,2);put(76,32);put(80,4);put(84,tiny.format);
    assert(ValidateWorldDds(tiny,b,m));b[128]=7;b[136]=9;
    std::array<uint8_t,16> dst{};assert(CopyWorldMip(b,m[1],dst.data(),16)&&dst[0]==9);
    assert(!CopyWorldMip(b,m[0],dst.data(),7));
    auto invalid=tiny;invalid.levels=4;assert(!WorldMipLayout(invalid,m));
    b[112]=1;assert(!ValidateWorldDds(tiny,b,m));
    WorldTextureCatalog empty;assert(!empty.Parse(b));
    WorldMaterialCatalog emptyMat;assert(!emptyMat.Parse(b));
    if(argc==1)return 0;
    assert(argc==7); // catalog, wire, four ARC segments
    const auto cat=read(argv[1]),wire=read(argv[2]);
    WorldTextureCatalog textures;WorldMaterialCatalog materials;
    assert(textures.Parse(cat)&&materials.Parse(wire));
    assert(textures.Rows().size()==1328&&materials.Rows().size()==3662);
    for(const auto& r:materials.Rows()){
        assert(materials.Find(r.model,r.ordinal)==&r);
        for(auto id:r.material.textures)assert(textures.Find(id));
    }
    std::array<std::ifstream,4> files;std::array<uint64_t,5> ends{};
    for(unsigned i=0;i<4;++i){
        files[i].open(argv[3+i],std::ios::binary|std::ios::ate);assert(files[i]);
        ends[i+1]=ends[i]+uint64_t(files[i].tellg());
    }
    assert(ends.back()==WorldTextureArchiveBytes);
    unsigned mipCount=0;
    for(const auto& r:textures.Rows()){
        assert(textures.Find(r.id)==&r);
        std::vector<uint8_t> raw(r.bytes);uint64_t at=r.offset;size_t done=0;
        while(done<raw.size()){
            size_t idx=std::upper_bound(ends.begin(),ends.end(),at)-ends.begin()-1;
            assert(idx<4);
            size_t n=size_t(std::min<uint64_t>(raw.size()-done,ends[idx+1]-at));
            files[idx].seekg(std::streamoff(at-ends[idx]));
            assert(files[idx].read(reinterpret_cast<char*>(raw.data()+done),std::streamsize(n)));
            at+=n;done+=n;
        }
        assert(ValidateWorldDds(r,raw,m));
        for(unsigned i=0;i<r.levels;++i){
            auto pitch=m[i].rowBytes+32u;
            std::vector<uint8_t> copied(size_t(pitch)*m[i].rows,0xCD);
            assert(CopyWorldMip(raw,m[i],copied.data(),int(pitch)));
            for(unsigned j=0;j<m[i].rows;++j){
                assert(!std::memcmp(copied.data()+size_t(j)*pitch,raw.data()+m[i].offset+size_t(j)*m[i].rowBytes,m[i].rowBytes));
                for(unsigned k=m[i].rowBytes;k<pitch;++k)assert(copied[size_t(j)*pitch+k]==0xCD);
            }
            ++mipCount;
        }
    }
    auto broken=cat;broken[56+12]=0;
    WorldTextureCatalog bad;assert(!bad.Parse(broken));
    auto badwire=wire;badwire[32]^=1;WorldMaterialCatalog badmat;assert(!badmat.Parse(badwire));
    std::cout<<textures.Rows().size()<<" textures, "<<materials.Rows().size()<<" materials, "<<mipCount<<" mip uploads checked\n";
}
