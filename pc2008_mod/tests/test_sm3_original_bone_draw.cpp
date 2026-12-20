#include "Sm3OriginalBoneDrawWitness.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <vector>
using namespace hulkpc::sm3;
struct Field{uint32_t name,encoded;};
struct Schema{unsigned slots,passes;std::vector<Field> fields;};
struct PcRoute{uint32_t stage,kind,group,slot,reg,count;};
struct PcRoutes{uint32_t effect,ordinal,passes;std::vector<PcRoute> rows;};
struct PcMaterial{uint32_t effect,ordinal;std::vector<Field> parameters;std::vector<BoneSlot> slots;};
struct SourceRun{uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
struct Reader{
    std::span<const uint8_t> bytes;size_t at{};
    uint32_t word(){assert(bytes.size()-at>=4);auto* p=bytes.data()+at;at+=4;
        return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
};
static uint32_t bits(unsigned i){
    // Distinct finite words include negative zero and subnormals.
    if(i%31==0)return 0x80000000u;
    if(i%37==0)return 0x00000001u;
    return (i&1?0xbf000000u:0x3f000000u)|(i&0x007fffffu);
}
static void verifyWriter(const BoneArrayLayout& layout){
    std::vector<BoneSlot> slots(layout.slots);std::vector<uint8_t> valid(layout.slots);
    for(unsigned i=0;i<slots.size();++i)for(unsigned j=0;j<4;++j)slots[i][j]=bits(i*4+j+20000);
    std::array<EorBoneMatrix,31> matrices{};
    for(unsigned i=0;i<31;++i)for(unsigned j=0;j<4;++j)for(unsigned k=0;k<4;++k)matrices[i][j][k]=bits(i*16+j*4+k);
    const auto initial=slots;
    for(bool prev:{false,true})for(unsigned first=0;first<=31;++first){
        slots=initial;std::fill(valid.begin(),valid.end(),0);
        const auto start=(prev?layout.previous:layout.current)+first*4;
        auto selected=std::span<const EorBoneMatrix>(matrices).first(31-first);
        assert(WriteEorBoneMatrices(layout,prev,first,selected,slots,valid));
        for(unsigned i=0;i<slots.size();++i){
            const bool written=i>=start&&i-start<4*selected.size();
            assert(valid[i]==written);
            assert(slots[i]==(written?matrices[(i-start)/4][(i-start)%4]:initial[i]));
        }
        auto saved=slots;auto flags=valid;
        assert(!WriteEorBoneMatrices(layout,prev,first+1,selected,slots,valid)&&slots==saved&&valid==flags);
        auto bad=matrices;bad[30][3][3]=0x7f800000u;
        assert(!WriteEorBoneMatrices(layout,prev,0,bad,slots,valid)&&slots==saved&&valid==flags);
    }
}
static void verifyEmptyPalette(){
    constexpr uint32_t mesh=0x10000,indirect=0x10100,data=0x10200;
    std::array<uint8_t,1024> mem{};
    auto store=[&](uint32_t address,const auto& value){
        std::memcpy(mem.data()+address-mesh,&value,sizeof(value));
    };
    auto read=[&](uint32_t address,void* dst,size_t n){
        if(address<mesh||address-mesh>=mem.size()||n>mem.size()-(address-mesh))return false;
        std::memcpy(dst,mem.data()+address-mesh,n);return true;
    };
    store(mesh,0x008021a8u);
    std::array<uint32_t,3> header{};
    store(mesh+0x18,header);
    assert(HasEmptyOriginalMeshPalette(read,mesh));
    // An empty but reserved array is valid for both tagged pointer forms.
    header={data|1u,0u,16u};store(mesh+0x18,header);
    assert(HasEmptyOriginalMeshPalette(read,mesh));
    store(indirect,data);header={indirect,0u,16u};store(mesh+0x18,header);
    assert(HasEmptyOriginalMeshPalette(read,mesh));
    auto saved=header;
    header[1]=1;store(mesh+0x18,header);
    assert(!HasEmptyOriginalMeshPalette(read,mesh));
    header={indirect,0u,15u};store(mesh+0x18,header);
    assert(HasEmptyOriginalMeshPalette(read,mesh));
    header={0u,0u,1u};store(mesh+0x18,header);
    assert(!HasEmptyOriginalMeshPalette(read,mesh));
    header={data|1u,0u,BoneMatrixCapacity+1u};store(mesh+0x18,header);
    assert(!HasEmptyOriginalMeshPalette(read,mesh));
    header={0x103f1u,0u,16u};store(mesh+0x18,header);
    assert(!HasEmptyOriginalMeshPalette(read,mesh));
    header=saved;store(mesh+0x18,header);
    auto unstable=[&](uint32_t address,void* dst,size_t n){
        if(!read(address,dst,n))return false;
        if(address==mesh+0x18){
            static unsigned calls=0;
            if(++calls==2)static_cast<uint32_t*>(dst)[2]++;
        }
        return true;
    };
    assert(!HasEmptyOriginalMeshPalette(unstable,mesh));
    store(mesh,0x008021acu);
}
static void verifyPalette(std::span<const uint16_t> palette){
    constexpr uint32_t mesh=0x10000, indirect=0x10100,data=0x10200;
    std::array<uint8_t,1024> mem{};
    auto store=[&](uint32_t address,const auto& v){std::memcpy(mem.data()+address-mesh,&v,sizeof(v));};
    auto read=[&](uint32_t address,void* dst,size_t n){
        if(address<mesh||address-mesh>=mem.size()||n>mem.size()-(address-mesh))return false;
        std::memcpy(dst,mem.data()+address-mesh,n);return true;};
    store(mesh,0x008021a8u);store(mesh+0x1c,static_cast<uint32_t>(palette.size()));store(mesh+0x20,static_cast<uint32_t>(palette.size()));
    store(indirect,data);std::memcpy(mem.data()+data-mesh,palette.data(),palette.size_bytes());
    for(uint32_t encoded:{data|1u,indirect}){
        store(mesh+0x18,encoded);OriginalMeshPalette p;
        assert(ReadOriginalMeshPalette(read,mesh,p)&&p.encoded==encoded&&p.data==data&&MatchesOriginalPalette(p,palette));
        auto saved=p;
        auto wrong=std::vector<uint16_t>(palette.begin(),palette.end());wrong[0]=uint16_t((wrong[0]+1)%122);
        assert(!MatchesOriginalPalette(p,wrong));
        store(mesh+0x20,0u);assert(!ReadOriginalMeshPalette(read,mesh,p)&&p==saved);store(mesh+0x20,static_cast<uint32_t>(palette.size()));
        store(data,uint16_t(122));assert(!ReadOriginalMeshPalette(read,mesh,p)&&p==saved);store(data,palette[0]);
        unsigned reads=0;
        auto changing=[&](uint32_t addr,void* dst,size_t n){if(!read(addr,dst,n))return false;
            if(addr==data&&++reads==2)static_cast<uint8_t*>(dst)[0]^=1;
            return true;};
        assert(!ReadOriginalMeshPalette(changing,mesh,p)&&p==saved);
    }
}
static unsigned verifyPcRoute(const Schema& s,const PcRoutes& routes){
    PcMaterial material{routes.effect,routes.ordinal,s.fields,std::vector<BoneSlot>(s.slots)};
    for(unsigned i=0;i<material.slots.size();++i)for(unsigned j=0;j<4;++j)material.slots[i][j]=bits(i*4+j+300);
    unsigned tests=0;
    auto read=[&](unsigned reg,std::span<BoneSlot> target){assert(reg==21&&target.size()==124);
        std::copy_n(material.slots.begin(),124,target.begin());return true;};
    for(unsigned n=1;n<=31;++n){
        OriginalBoneDrawWitness witness;
        assert(WitnessOriginalBoneDraw(material,routes,n,read,witness)&&witness.count==n);
        for(unsigned i=0;i<31;++i)for(unsigned j=0;j<4;++j)
            assert(witness.matrices[i][j]==(i<n?material.slots[4*i+j]:BoneSlot{}));
        auto saved=witness;
        for(unsigned reg=0;reg<124;++reg){
            auto corrupt=[&](unsigned base,std::span<BoneSlot> target){read(base,target);target[reg][3]^=1;return true;};
            assert(!WitnessOriginalBoneDraw(material,routes,n,corrupt,witness)&&witness==saved);++tests;
        }
        auto bad=routes;bad.rows.push_back({1,0,0,0,21,1});
        assert(!WitnessOriginalBoneDraw(material,bad,n,read,witness)&&witness==saved);
        bad=routes;bad.ordinal=1;assert(!WitnessOriginalBoneDraw(material,bad,n,read,witness)&&witness==saved);
        assert(!WitnessOriginalBoneDraw(material,routes,32,read,witness)&&witness==saved);
    }
    return tests;
}
int main(int argc,char** argv){
    verifyEmptyPalette();
    BoneArrayLayout layout{};std::vector<Field> empty;
    assert(!FindBoneArrayLayout(256,empty,layout));
    if(argc==1)return 0;
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(f),{}};assert(bytes.size()>=24&&!std::memcmp(bytes.data(),"HSM3BNE1",8));
    Reader r{bytes,8};assert(r.word()==269&&r.word()==5&&r.word()==514&&r.word()==24);
    using Key=std::pair<unsigned,uint32_t>;std::map<Key,Schema> schemas;std::map<Key,BoneArrayLayout> layouts;
    std::array<unsigned,2> counts{};
    for(unsigned i=0;i<269;++i){const auto p=r.word(),effect=r.word(),slots=r.word(),n=r.word(),passes=r.word();assert(p<=1&&n<=64);
        Schema s{slots,passes,{}};for(unsigned j=0;j<n;++j)s.fields.push_back({r.word(),r.word()});
        BoneArrayLayout l{};bool present=std::any_of(s.fields.begin(),s.fields.end(),[](const auto& v){return v.name==BoneMatsName;});
        assert(FindBoneArrayLayout(slots,s.fields,l)==present);
        if(present){++counts[p];assert(layouts.emplace(Key{p,effect},l).second);verifyWriter(l);
            auto saved=l;auto bad=s.fields;bad.push_back({0x12345678u,0x00220000u|l.current});
            assert(!FindBoneArrayLayout(slots,bad,l)&&l==saved);}
        assert(schemas.emplace(Key{p,effect},std::move(s)).second);
    }
    assert(counts[0]==28&&counts[1]==35);unsigned rejected=0;
    for(unsigned i=0;i<5;++i){const auto key=r.word(),ordinal=r.word(),passes=r.word(),n=r.word();PcRoutes routes{key,ordinal,passes,{}};
        for(unsigned j=0;j<n;++j)routes.rows.push_back({r.word(),r.word(),r.word(),r.word(),r.word(),r.word()});
        rejected+=verifyPcRoute(schemas.at({0,key}),routes);}
    for(unsigned i=0;i<514;++i){const auto key=r.word(),ordinal=r.word();assert(ordinal<schemas.at({1,key}).passes);
        SourceRun run{r.word(),r.word(),r.word(),r.word(),r.word(),r.word(),r.word()};const auto& l=layouts.at({1,key});
        assert(MatchesSourceBoneRun(l,run));++run.slot;assert(!MatchesSourceBoneRun(l,run));}
    unsigned sourceSkinned=0;
    for(unsigned i=0;i<24;++i){assert(r.word());r.word();r.word();const auto effect=r.word(),n=r.word();assert(n&&n<=31);
        std::array<uint16_t,31> p{};for(unsigned j=0;j<n;++j)p[j]=static_cast<uint16_t>(r.word());
        verifyPalette(std::span<const uint16_t>(p).first(n));sourceSkinned+=layouts.contains({1,effect});}
    assert(r.at==bytes.size()&&sourceSkinned==18&&rejected==5*31*124);
    std::cout<<"269 original descriptors, "<<counts[0]<<" PC / "<<counts[1]<<" USA bone layouts; 5 PC and 514 USA bone runs; 24 real paired palettes, 18 with source BoneMats; "<<rejected<<" corrupted GPU upload vectors rejected\n";
}
