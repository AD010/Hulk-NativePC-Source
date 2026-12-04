#include "Sm3WorldHdOverrides.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace hulkpc::sm3;
static std::vector<uint8_t> Read(const char* path){
    std::ifstream f(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
int main(int argc,char** argv){
    if(argc==1){
        WorldTextureCatalog empty;WorldHdOverrides candidate;
        std::vector<uint8_t> bad(WorldHdDirectoryBytes);
        assert(!candidate.Parse(bad,empty)&&!candidate.Find(1)&&!candidate.Effective(empty,1));
        std::memcpy(bad.data(),"HSM3HDX1",8);bad[8]=1;bad[12]=53;
        assert(!candidate.Parse(bad,empty));
        return 0;
    }
    assert(argc==3);
    const auto b=Read(argv[1]),h=Read(argv[2]);
    WorldTextureCatalog base;
    assert(base.Parse(b)&&h.size()==WorldHdArchiveBytes);
    WorldHdOverrides hd;
    const auto dir=std::span<const uint8_t>(h).first(WorldHdDirectoryBytes);
    assert(hd.Parse(dir,base)&&hd.Rows().size()==53);
    unsigned mips=0,upgrades=0;
    for(const auto& r:base.Rows()){
        auto e=hd.Effective(base,r.id);
        assert(e&&e->id==r.id);mips+=e->levels;
        if(e!=&r){
            ++upgrades;
            std::array<WorldMip,14> layout{};
            auto data=std::span<const uint8_t>(h).subspan(e->offset,e->bytes);
            assert(ValidateWorldDds(*e,data,layout));
            for(unsigned i=0;i<e->levels;++i){
                const auto& m=layout[i];
                const int pitch=int(m.rowBytes+7);
                std::vector<uint8_t> dst(size_t(pitch)*m.rows,0x77);
                assert(CopyWorldMip(data,m,dst.data(),pitch));
                for(unsigned j=0;j<m.rows;++j){
                    assert(!std::memcmp(dst.data()+size_t(j)*pitch,data.data()+m.offset+size_t(j)*m.rowBytes,m.rowBytes));
                    assert(dst[size_t(j)*pitch+m.rowBytes]==0x77);
                }
                assert(!CopyWorldMip(data,m,dst.data(),int(m.rowBytes)-1));
            }
        }
    }
    assert(upgrades==53&&mips==9772);
    auto corrupt=std::vector<uint8_t>(dir.begin(),dir.end());
    corrupt[20]^=1; assert(!hd.Parse(corrupt,base));
    corrupt.assign(dir.begin(),dir.end());corrupt[32]=corrupt[33]=corrupt[34]=corrupt[35]=0;
    assert(!hd.Parse(corrupt,base));
    assert(!hd.Parse(dir.first(dir.size()-1),base));
    assert(hd.Rows().size()==53);
    std::cout<<"53 override DDS; 1328 effective textures; 9772 effective mips\n";
}
