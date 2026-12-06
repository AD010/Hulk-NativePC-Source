#include "Sm3OriginalTechniqueCatalog.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
struct Memory {
    static constexpr uint32_t effect=0x100000,table=0x101000;
    std::vector<uint8_t> bytes=std::vector<uint8_t>(0x20000,0xcc);
    bool operator()(uint32_t p,void* dst,size_t n)const{
        if(p<effect||p-effect>bytes.size()||n>bytes.size()-(p-effect))return false;
        std::memcpy(dst,bytes.data()+p-effect,n);return true;
    }
    void write(uint32_t p,const void* data,size_t n){assert(p>=effect&&p-effect+n<=bytes.size());std::memcpy(bytes.data()+p-effect,data,n);}
    void u(uint32_t p,uint32_t v){write(p,&v,4);}
    void name(uint32_t p,const TechniqueName& v){u(p,p+8);u(p+4,64);auto n=v;auto z=std::find(n.begin(),n.end(),uint8_t(0));assert(z!=n.end());std::fill(z+1,n.end(),0xaa);write(p+8,n.data(),n.size());}
    void fill(const OriginalTechniqueEffect& e,uint32_t ordinal){u(effect,0x7fc710);name(effect+0x1f4,e.name);write(effect+0x240,e.header.data(),14);u(effect+0x250,table);u(effect+0x254,static_cast<uint32_t>(e.rows.size()));u(effect+0x258,static_cast<uint32_t>(e.rows.size()));u(effect+0x2c8,ordinal);
        for(size_t i=0;i<e.rows.size();++i){const uint32_t a=table+static_cast<uint32_t>(i)*92;name(a,e.rows[i].name);write(a+0x4c,e.rows[i].fields.data(),13);}}
};
static void unit(){
    TechniqueName n{};std::memcpy(n.data(),"Deferred",8);assert(TechniqueNameValid(n)&&TechniqueCrc(n,false)==0x5a128accu);n[63]=1;assert(!TechniqueNameValid(n));
    OriginalTechniqueCatalog c;MaterialRuns runs;assert(!c.Parse({},runs));uint32_t o=123;assert(!c.SameLabel(1,0,1,o)&&o==123);
    OriginalTechniqueEffect e{};OriginalTechniqueSnapshot result{};Memory mem;assert(!ReadOriginalTechnique(mem,e,Memory::effect,result));
}
#ifdef HULK_STAGE_OPENSSL_TEST
static std::vector<uint8_t> file(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static std::string sha(std::span<const uint8_t> b){std::array<uint8_t,32> h{};assert(SHA256(b.data(),b.size(),h.data()));std::string s;for(auto v:h){s+="0123456789abcdef"[v>>4];s+="0123456789abcdef"[v&15];}return s;}
static void corpus(char** argv){
    const auto bank=file(argv[1]),mat=file(argv[2]),owners=file(argv[3]);
    assert(sha(bank)=="7cc740cf30a5835bd790390f6c3837309dc37237fd31f796a867822a4db88f00");
    assert(sha(mat)=="d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92");
    const bool expanded=sha(owners)=="00ad4236012d539ac34c9b30645b45e8b9a0b673e91e061c1360c4117a70eab3";
    assert(expanded||sha(owners)=="ae17c6e427a7618692154d5ff01fbe70ce1867af926b1956d6088a25de5059a4");
    MaterialRuns runs;assert(runs.Parse(mat));OriginalTechniqueCatalog c;assert(c.Parse(bank,runs));assert(c.Pc().size()==36&&c.Source().size()==233&&c.Classes().size()==7);
    unsigned ok=0,bad=0,matched=0,unmatched=0;
    for(const auto& [key,e]:c.Pc())for(uint32_t i=0;i<e.rows.size();++i){Memory m;m.fill(e,i);OriginalTechniqueSnapshot result{};assert(ReadOriginalTechnique(m,e,Memory::effect,result));assert(result.id==key&&result.ordinal==i&&result.nameCrc==TechniqueU32(e.rows[i].fields.data()));++ok;
        for(const uint32_t a:{Memory::effect,Memory::effect+0x1f4,Memory::effect+0x1f8,Memory::effect+0x1fc,Memory::effect+0x240,Memory::effect+0x250,Memory::effect+0x254,Memory::effect+0x258,Memory::effect+0x2c8,Memory::table,Memory::table+4,Memory::table+8,Memory::table+0x4c,Memory::table+0x58}){auto altered=m;altered.u(a,0xffffffffu);auto saved=result;assert(!ReadOriginalTechnique(altered,e,Memory::effect,result)&&result==saved);++bad;}
        unsigned reads=0;auto changing=[&](uint32_t p,void* out,size_t n){if(p==Memory::effect+0x2c8&&++reads==2){uint32_t v=static_cast<uint32_t>(e.rows.size());std::memcpy(out,&v,4);return true;}return m(p,out,n);};assert(!ReadOriginalTechnique(changing,e,Memory::effect,result));++bad;
    }
    for(size_t at=24+(expanded?750u:697u)*76;at<owners.size();at+=56){auto p=owners.data()+at;const auto* e=c.NativeClass(TechniqueU32(p+28));assert(e&&e->rows.size()==3);for(uint32_t i=0;i<3;++i){uint32_t source=0xffffffffu;const bool yes=c.SameLabel(e->id,i,TechniqueU32(p+40),source);if(yes){assert(source==i&&i<2);++matched;}else{assert(source==0xffffffffu);++unmatched;}}}
    assert(ok==98&&matched==(expanded?6022u:5548u)&&unmatched==(expanded?3107u:2870u));
    const auto& rope=c.Source().at(0x878b3a83u);assert(TechniqueU32(rope.rows[3].fields.data())==0x5a128accu);uint32_t value=999;assert(!c.SameLabel(0x81d1f366u,0,rope.id,value)&&value==999);
    for(size_t p:{size_t(0),size_t(8),size_t(12),size_t(20),size_t(28),size_t(32),size_t(36),bank.size()-1}){auto b=bank;b[p]^=0xff;assert(!c.Parse(b,runs)&&c.Pc().size()==36);++bad;}
    std::cout<<ok<<" native technique snapshots, "<<matched<<" unique role candidates, "<<unmatched<<" unmatched, "<<bad<<" rejection cases\n";
}
#endif
int main(int argc,char** argv){unit();
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==1)return 0;
    assert(argc==4);corpus(argv);
#else
    (void)argv;assert(argc==1);
#endif
}
