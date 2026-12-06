#pragma once
// Original serialized effect/technique identities. Equal technique labels do
// NOT establish equivalent render state, shaders, lighting or render targets.
#include "Sm3MaterialRuns.h"
#include <algorithm>
#include <string>
#include <set>
#include <tuple>

namespace hulkpc::sm3 {
inline constexpr size_t OriginalTechniqueBankBytes=229661;
inline constexpr wchar_t OriginalTechniqueBankSha[]=L"7cc740cf30a5835bd790390f6c3837309dc37237fd31f796a867822a4db88f00";
using TechniqueName=std::array<uint8_t,64>;
struct OriginalTechnique {
    TechniqueName name{};
    std::array<uint8_t,13> fields{};
    bool operator==(const OriginalTechnique&)const noexcept=default;
};
struct OriginalTechniqueEffect {
    uint32_t id{};
    TechniqueName name{};
    std::array<uint8_t,14> header{};
    std::vector<OriginalTechnique> rows;
};
inline uint32_t TechniqueU32(const uint8_t* p)noexcept {
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
inline uint32_t TechniqueCrc(const TechniqueName& name,bool upper)noexcept{
    uint32_t c=0xffffffffu;
    for(auto b:name){if(!b)break;if(upper&&b>='a'&&b<='z')b=uint8_t(b-32);
        c^=b;for(unsigned j=0;j<8;++j)c=(c>>1)^((c&1u)?0xedb88320u:0u);}
    return ~c;
}
inline bool TechniqueNameValid(const TechniqueName& name)noexcept{
    const auto stop=std::find(name.begin(),name.end(),uint8_t(0));
    return stop!=name.begin()&&stop!=name.end()&&
        std::all_of(name.begin(),stop,[](uint8_t c){return c>=32&&c<127;})&&
        std::all_of(stop,name.end(),[](uint8_t c){return c==0;});
}
class OriginalTechniqueCatalog {
    std::map<uint32_t,OriginalTechniqueEffect> pc_,source_;
    std::map<uint32_t,uint32_t> classes_;
public:
    const auto& Pc()const noexcept{return pc_;}
    const auto& Source()const noexcept{return source_;}
    const auto& Classes()const noexcept{return classes_;}
    const OriginalTechniqueEffect* NativeClass(uint32_t cls)const noexcept{
        const auto c=classes_.find(cls);if(c==classes_.end())return nullptr;
        const auto p=pc_.find(c->second);return p==pc_.end()?nullptr:&p->second;
    }
    bool Parse(std::span<const uint8_t> b,const MaterialRuns& runs){
        if(b.size()!=OriginalTechniqueBankBytes||std::memcmp(b.data(),"HSM3TEC1",8)||
           TechniqueU32(b.data()+8)!=1||TechniqueU32(b.data()+12)!=36||TechniqueU32(b.data()+16)!=233||
           TechniqueU32(b.data()+20)!=98||TechniqueU32(b.data()+24)!=2597||TechniqueU32(b.data()+28)!=7)return false;
        OriginalTechniqueCatalog next;size_t at=32;unsigned totals[2]{};unsigned duplicates=0;
        for(unsigned side=0;side<2;++side){
            auto& target=side?next.source_:next.pc_;uint32_t previous=0;
            for(unsigned i=0;i<(side?233u:36u);++i){
                if(b.size()-at<82)return false;
                OriginalTechniqueEffect e{};e.id=TechniqueU32(b.data()+at);
                std::copy_n(b.data()+at+4,64,e.name.begin());std::copy_n(b.data()+at+68,14,e.header.begin());at+=82;
                if(!e.id||e.id<=previous||!TechniqueNameValid(e.name)||TechniqueCrc(e.name,true)!=e.id||
                   e.header[0]!=e.header[1]||e.header[0]!=e.header[2]||e.header[0]!=e.header[5]||e.header[3]!=3||
                   e.header[0]>(b.size()-at)/77)return false;
                std::set<uint32_t> seen;
                for(unsigned j=0;j<e.header[0];++j,at+=77){
                    OriginalTechnique t{};std::copy_n(b.data()+at,64,t.name.begin());std::copy_n(b.data()+at+64,13,t.fields.begin());
                    const auto crc=TechniqueU32(t.fields.data());
                    if(!TechniqueNameValid(t.name)||TechniqueCrc(t.name,false)!=crc||
                       t.fields[8]!=j||t.fields[9]!=j||t.fields[10]!=j)return false;
                    if(!seen.insert(crc).second){
                        // Original USA Rope has two Deferred techniques. Preserve
                        // both; name-only selection of that role must fail.
                        if(!side||e.id!=0x878b3a83u||j!=3||crc!=0x5a128accu)return false;
                        ++duplicates;
                    }
                    if(side&&!runs.Find(e.id,j))return false;
                    e.rows.push_back(t);
                }
                totals[side]+=static_cast<unsigned>(e.rows.size());previous=e.id;
                if(!target.emplace(e.id,std::move(e)).second)return false;
            }
        }
        if(totals[0]!=98||totals[1]!=2597||duplicates!=1||runs.PassCount()!=2597||b.size()-at!=56)return false;
        constexpr std::array<std::pair<uint32_t,uint32_t>,7> expected{{
            {0xbb1a407du,0x81d1f366u},{0x80b5ae7bu,0xd84dc811u},{0x54893704u,0x8fc9e156u},
            {0x1e91b48au,0xa33fdd65u},{0x61d217b2u,0x91b62517u},{0xa9d2b907u,0x7a4aac18u},{0x9849a260u,0x4e31b0d6u}}};
        uint32_t last=0;
        for(unsigned i=0;i<7;++i,at+=8){const auto c=TechniqueU32(b.data()+at),e=TechniqueU32(b.data()+at+4);
            if(c<=last||std::find(expected.begin(),expected.end(),std::pair{c,e})==expected.end()||
               !next.pc_.contains(e)||!next.classes_.emplace(c,e).second)return false;
            last=c;
        }
        *this=std::move(next);return true;
    }
    // A role candidate, never an authorization to submit a replacement draw.
    bool SameLabel(uint32_t pcEffect,uint32_t pcOrdinal,uint32_t sourceEffect,uint32_t& ordinal)const noexcept{
        const auto p=pc_.find(pcEffect),s=source_.find(sourceEffect);
        if(p==pc_.end()||s==source_.end()||pcOrdinal>=p->second.rows.size())return false;
        const auto& t=p->second.rows[pcOrdinal];uint32_t found=0;unsigned hits=0;
        for(size_t i=0;i<s->second.rows.size();++i){const auto& r=s->second.rows[i];
            if(r.name==t.name&&TechniqueU32(r.fields.data())==TechniqueU32(t.fields.data())){found=static_cast<uint32_t>(i);++hits;}}
        if(hits!=1)return false;
        ordinal=found;return true;
    }
};
struct OriginalTechniqueSnapshot {
    uint32_t effect{},table{},capacity{},id{},ordinal{},nameCrc{};
    bool operator==(const OriginalTechniqueSnapshot&)const noexcept=default;
};
// Native loader 005a361c, 005a384b: effect+1f4 and row+0 are
// inline string wrappers (ptr to +8, capacity 64). Serialized header at
// effect+240; 13-byte technique fields at row+4c. 005a3b93 returns
// a one-based name lookup; 005a3bcf stores ordinal-1 at +2c8.
// Authenticate the whole live technique table and its native class effect,
// not just the current ordinal or a hash shared by unrelated effects.
template<class Read>
bool ReadOriginalTechnique(Read& read,const OriginalTechniqueEffect& expected,uint32_t effect,OriginalTechniqueSnapshot& output){
    auto at=[&](uint32_t base,uint32_t off,void* dst,size_t n){
        return base>=0x10000u&&off<=0xffffffffu-base&&n&&n-1<=0xffffffffu-base-off&&read(base+off,dst,n);};
    auto word=[&](uint32_t base,uint32_t off,uint32_t& v){return at(base,off,&v,4);};
    auto name=[&](uint32_t address,const TechniqueName& want){
        uint32_t ptr=0,capacity=0;
        TechniqueName got{};
        if(address>0xffffffb7u||!word(address,0,ptr)||ptr!=address+8||!word(address,4,capacity)||capacity!=64||
           !at(ptr,0,got.data(),got.size()))return false;
        // Uninitialized padding in native strings is not serialized data.
        const auto stop=std::find(got.begin(),got.end(),uint8_t(0));
        if(stop==got.end())return false;
        std::fill(stop,got.end(),uint8_t(0));return got==want;
    };
    auto capture=[&](OriginalTechniqueSnapshot& x){
        uint32_t vt=0,count=0;std::array<uint8_t,14> h{};
        if(expected.rows.empty()||!word(effect,0,vt)||vt!=0x7fc710u||effect>0xfffffd33u||
           !name(effect+0x1f4,expected.name)||!at(effect,0x240,h.data(),h.size())||h!=expected.header||
           !word(effect,0x250,x.table)||!word(effect,0x254,count)||count!=expected.rows.size()||
           !word(effect,0x258,x.capacity)||x.capacity<count||x.capacity>255||!word(effect,0x2c8,x.ordinal)||x.ordinal>=count||
           x.table<0x10000u||(x.table&3u)||uint64_t(x.table)+uint64_t(count)*92>(uint64_t(1)<<32))return false;
        for(uint32_t i=0;i<count;++i){
            const uint32_t a=x.table+i*92;std::array<uint8_t,13> f{};
            if(!name(a,expected.rows[i].name)||!at(a,0x4c,f.data(),f.size())||f!=expected.rows[i].fields)return false;
        }
        x.effect=effect;x.id=expected.id;x.nameCrc=TechniqueU32(expected.rows[x.ordinal].fields.data());return true;
    };
    OriginalTechniqueSnapshot a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    output=a;return true;
}
}
