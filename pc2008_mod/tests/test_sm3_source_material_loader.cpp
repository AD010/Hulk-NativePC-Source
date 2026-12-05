#include "Sm3AuthoredMaterialCatalog.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
using namespace hulkpc::sm3;
static uint32_t u(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
static std::vector<uint8_t> read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
struct Reader {
    std::span<const uint8_t> raw;size_t at{};
    std::span<const uint8_t> take(size_t n){assert(n<=raw.size()-at);auto v=raw.subspan(at,n);at+=n;return v;}
    uint32_t word(){return u(take(4).data());}
};
int main(int argc,char** argv){
    SourceMaterialLoadPlan empty{};SourceMaterialInitial initial{};
    assert(!DecodeSourceMaterialPlan({},empty));
    assert(!DecodeSourceMaterialInitial(empty,{},1,1,initial));
    if(argc==1)return 0;
    assert(argc==3);
    auto fixture=read(argv[1]),bank=read(argv[2]);
    AuthoredMaterialCatalog catalog;assert(catalog.Parse(bank)&&catalog.Rows().size()==11622);
    Reader f{fixture},b{bank};
    auto h=f.take(16),bh=b.take(16);
    assert(std::equal(h.begin(),h.begin()+8,"HSM3LDT1")&&u(h.data()+8)==77&&u(h.data()+12)==11622);
    assert(std::equal(bh.begin(),bh.begin()+8,"HSM3WIR2")&&u(bh.data()+8)==2&&u(bh.data()+12)==11622);
    std::map<uint32_t,SourceMaterialLoadPlan> plans;
    for(unsigned i=0;i<77;++i){const auto effect=f.word();const auto size=f.word();auto bytes=f.take(size);SourceMaterialLoadPlan plan;
        assert(DecodeSourceMaterialPlan(bytes,plan));assert(plans.emplace(effect,plan).second);
        auto rejected=plan;
        assert(!DecodeSourceMaterialPlan(bytes.first(bytes.size()-1),rejected)&&rejected.fields==plan.fields);
        if(plan.fields.size()>1){std::swap(rejected.fields[0],rejected.fields[1]);assert(!ValidateSourceMaterialSchedule(rejected));}
    }
    unsigned numeric=0,textures=0,extra=0,words=0,slots=0,metal=0,plastic=0,unwritten=0;
    for(unsigned row=0;row<11622;++row){
        const auto model=f.word(),ordinal=f.word(),cls=f.word(),effect=f.word(),key=f.word(),size=f.word();auto wire=f.take(size);
        assert(model==b.word()&&ordinal==b.word()&&cls==b.word()&&effect==b.word()&&key==b.word());
        const auto countSlots=b.word(),h0=b.word(),h1=b.word(),count=b.word(),nt=b.word();
        const auto& plan=plans.at(effect);assert(plan.slots==countSlots&&plan.fields.size()==count);
        SourceMaterialInitial v;assert(DecodeSourceMaterialInitial(plan,wire,cls,key,v));
        assert(v.classId==cls&&v.key==key&&v.header0==h0&&v.header1==h1&&v.slots.size()==countSlots);
        const auto* stored=catalog.Find(model,ordinal);SourceMaterialInitial reconstructed;
        assert(stored&&stored->effect==effect&&stored->DecodeInitial(reconstructed)&&reconstructed==v);
        unsigned t=0;std::bitset<512> used;
        for(unsigned i=0;i<count;++i){const auto slot=b.word(),kind=b.word(),width=b.word(),name=b.word(),encoded=b.word();
            const auto& p=plan.fields[i];assert(p.slot==slot&&p.width==width&&p.nameCrc==name&&p.encoded==encoded);
            std::array<uint32_t,4> value{};for(auto& w:value)w=b.word();
            const auto& s=v.slots[slot];used.set(slot);assert(s.authoredWidth==width&&s.kind==p.kind);
            if(kind==1){assert(s.kind==SourceMaterialSlotKind::Texture&&s.textureId==value[0]&&(s.words==std::array<uint32_t,4>{}));++textures;++t;}
            else {assert(!s.textureId&&s.words==value);if(kind==0){assert(s.kind==SourceMaterialSlotKind::Numeric);++numeric;words+=width;}else{assert(kind==2&&(s.kind==SourceMaterialSlotKind::Extra2e||s.kind==SourceMaterialSlotKind::Extra2c));++extra;}}
        }
        assert(t==nt);slots+=countSlots;
        for(unsigned i=0;i<countSlots;++i)if(!used.test(i)){assert(v.slots[i]==SourceMaterialInitialSlot{});++unwritten;}
        auto saved=v;assert(!DecodeSourceMaterialInitial(plan,wire.first(wire.size()-4),cls,key,v)&&v==saved);
        auto bad=std::vector<uint8_t>(wire.begin(),wire.end());bad.back()^=1;
        assert(!DecodeSourceMaterialInitial(plan,bad,cls,key,v)&&v==saved);
        // Even a correctly recomputed CRC cannot allow a mismatched texture count.
        bad.assign(wire.begin(),wire.end());bad[15]^=1;
        assert(!DecodeSourceMaterialInitial(plan,bad,cls,WorldMaterialCrc(bad),v)&&v==saved);
        metal+=cls==0x4d82b383u;plastic+=cls==0x2d7fc44cu;
    }
    assert(f.at==fixture.size()&&b.at==bank.size()&&slots==164915&&textures==42357&&numeric==36212&&extra==753&&words==53481&&unwritten==85593&&metal+plastic==3662);
    std::cout<<plans.size()<<" original schemas; 11622 source materials; "<<slots<<" initial slots; "<<unwritten<<" unwritten; "<<textures<<" texture IDs; "<<words<<" numeric words; "<<extra<<" extra fields; "<<metal<<" Metal, "<<plastic<<" Plastic\n";
}
