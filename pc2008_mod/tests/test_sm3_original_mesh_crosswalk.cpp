#include "Sm3OriginalMeshCrosswalk.h"
#include <cassert>
#include <fstream>
#include <iterator>
using namespace hulkpc::sm3;
static std::vector<uint8_t> read(const char* p){
    std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char** argv){
    OriginalMeshCrosswalk table;
    assert(!table.Parse({},[](const auto&){return true;}));
    if(argc==1)return 0;
    assert(argc==2||argc==3);
    auto b=read(argv[1]);AuthoredMaterialCatalog source;
    if(argc==3){assert(source.Parse(read(argv[2]))&&table.ParseBank(b,source));}
    else assert(table.Parse(b,[](const auto&){return true;}));
    assert(table.Rows().size()==243);
    for(const auto& r:table.Rows()){
        OriginalModelMeshOwner o{};o.modelId=r.model;o.group=r.pcGroup;o.meshOrdinal=r.pcMesh;
        o.surfaceOrdinal=r.pcOrdinal;o.surfaceNameHash=r.nameHash;o.vertices=r.vertices;o.triangles=r.triangles;o.materialObject=7;
        assert(table.Find(o,7)==&r&&!table.Find(o,8));
        ++o.vertices;assert(!table.Find(o,7));--o.vertices;
        ++o.surfaceOrdinal;assert(!table.Find(o,7));--o.surfaceOrdinal;
        o.surfaceNameHash^=1;assert(!table.Find(o,7));
    }
    b[0]^=1;assert(!table.Parse(b,[](const auto&){return true;})&&table.Rows().size()==243);
    b[0]^=1;b.pop_back();assert(!table.Parse(b,[](const auto&){return true;}));
}
