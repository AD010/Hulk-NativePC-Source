#include "Sm3MeshOwnerTable.h"
#include "Sm3OwnerGeneration.h"
#include "Sm3WorldTextureGeneration.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace hulkpc::sm3;
static std::vector<uint8_t> read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static uint32_t u(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
int main(int argc,char** argv){
    OwnerGeneration gen{},previousGen{};
    assert(SelectOwnerGeneration(false,true,17,gen));
    assert(SelectOwnerGeneration(false,true,16,previousGen));
    assert(!SelectOwnerGeneration(true,false,17,gen));
    assert(MatchesOwnerGeneration(gen,390096,gen.indexSha,42945376,gen.modelSha));
    assert(!MatchesOwnerGeneration(gen,previousGen.indexBytes,previousGen.indexSha,gen.modelBytes,gen.modelSha));
    assert(MatchesOwnerAuxiliary(Destruction338QuickData,2776128,Destruction338QuickData.sha));
    assert(!MatchesOwnerAuxiliary(Destruction338QuickData,Destruction336QuickData.bytes,Destruction336QuickData.sha));
    for(unsigned g=0;g<20;++g)for(unsigned bits=0;bits<16;++bits){
        const bool rc=(bits&1)!=0,rr=(bits&2)!=0,oc=(bits&4)!=0,sr=(bits&8)!=0;
        auto mode=SelectOriginalDrawModes(rc,rr,oc,sr,g);
        assert(mode.capture==(rc&&oc)&&mode.replace==(rr&&sr&&g<11));
    }
    WorldTextureGeneration a{},b{};
    assert(SelectWorldTextureGeneration(true,16,previousGen.indexBytes,previousGen.indexSha,a));
    assert(SelectWorldTextureGeneration(true,17,gen.indexBytes,gen.indexSha,b));
    assert(a.archiveSha==b.archiveSha&&a.catalogSha==b.catalogSha&&a.archiveBytes==b.archiveBytes&&a.footer==b.footer);
    assert(!SelectWorldTextureGeneration(false,0,gen.indexBytes,gen.indexSha,b));
    assert(!SelectWorldTextureGeneration(true,16,gen.indexBytes,gen.indexSha,b));
    std::vector<OriginalMeshPair> rows;
    assert(!DecodeMeshOwnerTable({},10,[](const auto&){return true;},rows));
    if(argc==1)return 0;
    assert(argc==5);
    auto old=read(argv[1]),expanded=read(argv[2]),materials=read(argv[3]),geometry=read(argv[4]);
    assert(old.size()==Destruction336MeshCrosswalkBytes&&expanded.size()==Destruction338MeshCrosswalkBytes);
    assert(materials.size()==3320488&&!std::memcmp(materials.data(),"HSM3WIR2",8)&&u(materials.data()+12)==11622);
    assert(geometry.size()==3154336&&!std::memcmp(geometry.data(),"HSM3GIX1",8)&&u(geometry.data()+12)==17143);
    std::map<std::pair<uint32_t,uint32_t>,std::pair<uint32_t,uint32_t>> mat;
    for(size_t pos=16;pos<materials.size();){assert(materials.size()-pos>=40);const auto* p=materials.data()+pos;
        assert(mat.emplace(std::pair{u(p),u(p+4)},std::pair{u(p+8),u(p+16)}).second);
        const auto n=u(p+32);assert(n<=(materials.size()-pos-40)/36);pos+=40+36*n;}
    assert(mat.size()==11622);
    std::map<std::tuple<uint32_t,uint32_t,uint32_t>,std::array<uint32_t,5>> meshes;
    for(size_t pos=24;pos<geometry.size();pos+=184){const auto* p=geometry.data()+pos;
        assert(meshes.emplace(std::tuple{u(p),u(p+4),u(p+8)},std::array{u(p+12),u(p+16),u(p+24),u(p+28),u(p+44)}).second);}
    assert(meshes.size()==17143);
    auto source=[&](const OriginalMeshPair& r){auto m=mat.find({r.model,r.xboxOrdinal});auto g=meshes.find({r.model,r.xboxGroup,r.xboxMesh});
        return m!=mat.end()&&m->second==std::pair{r.xboxClass,r.xboxKey}&&g!=meshes.end()&&g->second[0]==r.xboxOrdinal&&g->second[1]==r.xboxClass&&g->second[2]==r.vertices&&g->second[3]==r.triangles*3;};
    assert(DecodeMeshOwnerTable(old,9,source,rows)&&rows.size()==1762);auto previous=rows;
    assert(!DecodeMeshOwnerTable(expanded,9,source,rows)&&rows==previous);
    assert(!DecodeMeshOwnerTable(old,10,source,rows)&&rows==previous);
    assert(DecodeMeshOwnerTable(expanded,10,source,rows)&&rows.size()==1763);
    unsigned rigid=0,skin=0,added=0;
    for(const auto& r:rows){const auto m=meshes.at({r.model,r.xboxGroup,r.xboxMesh});if(m[4])++skin;else ++rigid;
        auto i=std::lower_bound(previous.begin(),previous.end(),r.Key(),[](auto& a,auto k){return a.Key()<k;});
        if(i==previous.end()||i->Key()!=r.Key()){assert(!m[4]&&r.model==0xb2b522f6u&&r.xboxClass==0x4d82b383u&&r.pcClass==0xbb1a407du);++added;}else assert(*i==r);}
    assert(rigid==1739&&skin==24&&added==1);
    auto saved=rows;
    // Every actual source material key must pass the independently parsed catalog.
    for(size_t i=0;i<saved.size();++i){expanded[16+i*56+20]^=1;assert(!DecodeMeshOwnerTable(expanded,10,source,rows)&&rows==saved);expanded[16+i*56+20]^=1;}
    expanded.pop_back();assert(!DecodeMeshOwnerTable(expanded,10,source,rows)&&rows==saved);
    std::cout<<rows.size()<<" exact mesh owners; "<<added<<" new rigid Metal; 1763 corrupted material keys rejected\n";
}
