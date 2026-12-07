#include "Sm3AliasOwnerCrosswalk.h"
#include <fstream>
#include <iterator>
#include <iostream>
#include <openssl/sha.h>
#include <cstdlib>
using namespace hulkpc::sm3;
static void Need(bool ok){if(!ok)std::abort();}
static std::vector<uint8_t> Read(const char* p){std::ifstream f(p,std::ios::binary);Need(bool(f));return {std::istreambuf_iterator<char>(f),{}};}
static bool Hash(std::span<const uint8_t> b,std::array<uint8_t,32>& o){return SHA256(b.data(),b.size(),o.data())!=nullptr;}
int main(int argc,char** argv){
    Need(argc==6);GeometryCatalog g;AuthoredMaterialCatalog m;const auto gx=Read(argv[1]),wi=Read(argv[2]);Need(g.Parse(gx,GeometryBankBytes));Need(m.Parse(wi));auto prior=Read(argv[3]),bank=Read(argv[4]);const auto payload=Read(argv[5]);AliasOwnerCrosswalk a;Need(a.Load(prior,g,m,Hash)&&a.Models().size()==890&&a.Rows().size()==3694);Need(a.Load(bank,g,m,Hash)&&a.Models().size()==891&&a.Rows().size()==3698);
    const auto* model=a.Model(0x3bb77f91);std::array<uint8_t,32> hash{};Need(model&&model->source==0x0eab748e&&model->count==4&&Hash(payload,hash)&&hash==model->nativeDigest);
    unsigned rejected=0;auto fail=[&](const auto& b){Need(!a.Load(b,g,m,Hash));Need(a.Models().size()==891&&a.Rows().size()==3698&&a.Model(0x3bb77f91));++rejected;};
    for(size_t p=0;p<24;++p){auto b=bank;b[p]^=1;fail(b);}const auto it=std::lower_bound(a.Models().begin(),a.Models().end(),0x3bb77f91u,[](const auto& x,uint32_t id){return x.native<id;});size_t pos=24+76*size_t(it-a.Models().begin());for(size_t p=pos;p<pos+76;++p){auto b=bank;b[p]^=1;fail(b);}
    for(size_t i=0;i<a.Rows().size();++i)if(a.Rows()[i].native==0x3bb77f91u){size_t at=24+76*891+56*i;for(size_t p=at;p<at+56;++p){auto b=bank;b[p]^=1;fail(b);}}
    auto shortbank=bank;shortbank.pop_back();fail(shortbank);bank.push_back(0);fail(bank);
    std::cout<<"891 owners, 3698 meshes, turret exact digest; "<<rejected<<" rejected mutations\n";
}
