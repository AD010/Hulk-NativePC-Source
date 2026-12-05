#include "Sm3MeshOwnerTable.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
using namespace hulkpc::sm3;
static std::vector<uint8_t> read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static uint32_t u(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
int main(int argc,char** argv){
    // Synthetic rejection checks run under ordinary CTest. Full-corpus
    // checks below use the private original banks when explicitly supplied.
    std::vector<OriginalMeshPair> rows;
    auto accept=[](const auto&){return true;};
    assert(!DecodeMeshOwnerTable({},2,accept,rows));
    assert(!DecodeMeshOwnerTable({},3,accept,rows));
    assert(!DecodeMeshOwnerTable({},4,accept,rows));
    if(argc==1)return 0;
    assert(argc==5);
    auto old=read(argv[1]),expanded=read(argv[2]),materials=read(argv[3]),geometry=read(argv[4]);
    assert(old.size()==OriginalMeshCrosswalkBytes&&expanded.size()==ExpandedMeshCrosswalkBytes);
    assert(materials.size()==3320488&&!std::memcmp(materials.data(),"HSM3WIR2",8)&&u(materials.data()+12)==11622);
    assert(geometry.size()==3154336&&!std::memcmp(geometry.data(),"HSM3GIX1",8)&&u(geometry.data()+12)==17143);
    using Key=std::pair<uint32_t,uint32_t>;
    std::map<Key,std::pair<uint32_t,uint32_t>> mat;
    for(size_t pos=16;pos<materials.size();){assert(materials.size()-pos>=40);const auto* p=materials.data()+pos;
        assert(mat.emplace(Key{u(p),u(p+4)},std::pair{u(p+8),u(p+16)}).second);
        const auto n=u(p+32);assert(n<=(materials.size()-pos-40)/36);pos+=40+36*n;}
    assert(mat.size()==11622);
    std::map<std::tuple<uint32_t,uint32_t,uint32_t>,std::array<uint32_t,5>> meshes;
    for(size_t pos=24;pos<geometry.size();pos+=184){const auto* p=geometry.data()+pos;
        assert(meshes.emplace(std::tuple{u(p),u(p+4),u(p+8)},std::array{u(p+12),u(p+16),u(p+24),u(p+28),u(p+44)}).second);}
    assert(meshes.size()==17143);
    auto source=[&](const OriginalMeshPair& r){auto m=mat.find({r.model,r.xboxOrdinal});auto g=meshes.find({r.model,r.xboxGroup,r.xboxMesh});
        return m!=mat.end()&&m->second==std::pair{r.xboxClass,r.xboxKey}&&g!=meshes.end()&&g->second[0]==r.xboxOrdinal&&g->second[1]==r.xboxClass&&g->second[2]==r.vertices&&g->second[3]==r.triangles*3;};
    assert(DecodeMeshOwnerTable(old,2,source,rows)&&rows.size()==243);auto previous=rows;
    assert(!DecodeMeshOwnerTable(expanded,2,source,rows)&&rows==previous);
    assert(!DecodeMeshOwnerTable(old,3,source,rows)&&rows==previous);
    assert(DecodeMeshOwnerTable(expanded,3,source,rows)&&rows.size()==657);
    unsigned rigid=0,skin=0;for(const auto& r:rows){auto m=meshes.at({r.model,r.xboxGroup,r.xboxMesh});if(m[4])++skin;else ++rigid;}
    for(const auto& r:previous){auto i=std::lower_bound(rows.begin(),rows.end(),r.Key(),[](auto& a,auto k){return a.Key()<k;});assert(i!=rows.end()&&*i==r);}
    assert(rigid==633&&skin==24);
    auto saved=rows;expanded[16+20]^=1;assert(!DecodeMeshOwnerTable(expanded,3,source,rows)&&rows==saved);expanded[16+20]^=1;
    expanded.pop_back();assert(!DecodeMeshOwnerTable(expanded,3,source,rows)&&rows==saved);
    std::cout<<rows.size()<<" original owner rows; "<<rigid<<" rigid, "<<skin<<" palette-bearing; all 243 old rows preserved\n";
}
