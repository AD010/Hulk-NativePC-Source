#include "Sm3CompleteTextureCoverage.h"
#include <array>
#include <algorithm>
#include <utility>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <vector>
using namespace hulkpc::sm3;
struct Base {uint32_t id;};
struct Extra {Base texture;};
struct Field {uint32_t kind,width;std::array<uint32_t,4> words;};
struct Material {std::vector<Field> fields;};
static std::vector<uint8_t> read(const char* p){
    std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};
}
static uint32_t u(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
int main(int argc,char** argv){
    CompleteTextureCoverage result{};
    std::vector<Base> base;std::vector<Extra> extra;std::vector<Material> material;
    std::map<uint32_t,uint32_t> signs;
    auto has=[&](uint32_t id){return signs.contains(id);};
    assert(!VerifyCompleteTextureSources(base,extra,material,has,result));
    if(argc==1)return 0;
    assert(argc==5);
    auto b=read(argv[1]),e=read(argv[2]),s=read(argv[3]),m=read(argv[4]);
    assert(b.size()==79736&&u(b.data()+12)==1328&&!std::memcmp(b.data(),"HSM3TEX1",8));
    assert(e.size()==341840&&u(e.data()+12)==5341&&!std::memcmp(e.data(),"HSM3TEX2",8));
    assert(s.size()==53368&&u(s.data()+12)==6669&&!std::memcmp(s.data(),"HSM3SGN2",8));
    assert(m.size()==3320488&&u(m.data()+12)==11622&&!std::memcmp(m.data(),"HSM3WIR2",8));
    for(size_t i=56;i<b.size();i+=60)base.push_back({u(b.data()+i)});
    for(size_t i=16;i<e.size();i+=64)extra.push_back({{u(e.data()+i)}});
    for(size_t i=16;i<s.size();i+=8)assert(signs.emplace(u(s.data()+i),u(s.data()+i+4)).second);
    for(size_t at=16;at<m.size();){
        assert(m.size()-at>=40);
        auto n=u(m.data()+at+32);at+=40;
        assert(n<=(m.size()-at)/36);
        Material r;
        for(uint32_t i=0;i<n;++i,at+=36){
            auto p=m.data()+at;r.fields.push_back({u(p+4),u(p+8),{u(p+20),u(p+24),u(p+28),u(p+32)}});
        }
        material.push_back(std::move(r));
    }
    assert(VerifyCompleteTextureSources(base,extra,material,has,result));
    const CompleteTextureCoverage expected{1328,5341,6669,42357,5996};
    assert(result==expected);
    auto reject=[&]{assert(!VerifyCompleteTextureSources(base,extra,material,has,result)&&result==expected);};
    auto saved=extra[0].texture.id;
    extra[0].texture.id=base[0].id;reject();extra[0].texture.id=saved;
    extra[0].texture.id=0;reject();extra[0].texture.id=saved;
    auto sign=signs.extract(saved);reject();signs.insert(std::move(sign));
    auto f=std::find_if(material.begin(),material.end(),[](const auto& r){for(const auto& p:r.fields)if(p.kind==1)return true;return false;});
    assert(f!=material.end());
    auto p=std::find_if(f->fields.begin(),f->fields.end(),[](const auto& v){return v.kind==1;});
    auto id=p->words[0];p->words[0]=0;reject();p->words[0]=id;
    p->width=2;reject();p->width=1;
    material.pop_back();reject();
    std::cout<<expected.sourceIds<<" source IDs and "<<expected.materialReferences<<" material texture references verified; six rejection cases\n";
}
