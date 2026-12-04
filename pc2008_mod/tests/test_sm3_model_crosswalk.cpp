#include "Sm3OriginalModelCrosswalk.h"
#include <cassert>
#include <fstream>
#include <iterator>
using namespace hulkpc::sm3;
std::vector<uint8_t> read(const char* p){
    std::ifstream f(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
int main(int argc,char**argv){
    if(argc==1){
        OriginalSurfaceCrosswalk c;WorldMaterialCatalog m;
        std::vector<uint8_t> b(1420);
        assert(!c.Parse(b,m)&&c.Rows().empty());return 0;
    }
    assert(argc==3);
    auto b=read(argv[1]);auto w=read(argv[2]);
    WorldMaterialCatalog materials;OriginalSurfaceCrosswalk cross;
    assert(materials.Parse(w)&&cross.Parse(b,materials)&&cross.Rows().size()==39);
    for(const auto& p:cross.Rows()){
        OriginalModelMeshOwner o{};o.modelId=p.model;o.surfaceOrdinal=p.pcOrdinal;
        o.surfaceNameHash=p.nameHash;o.materialObject=0x10000;
        auto* hit=cross.Find(o,o.materialObject);
        assert(hit&&hit->xboxKey==p.xboxKey&&hit->xboxOrdinal==p.xboxOrdinal);
        assert(!cross.Find(o,o.materialObject+4));
        ++o.surfaceNameHash;assert(!cross.Find(o,o.materialObject));
    }
    b[16+20]^=1;assert(!cross.Parse(b,materials)&&cross.Rows().size()==39);
}
