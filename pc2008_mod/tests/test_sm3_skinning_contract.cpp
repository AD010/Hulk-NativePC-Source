#include "Sm3SkinningContract.h"
#include <array>
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
using namespace hulkpc::sm3;
static unsigned U32(const uint8_t* p) {
    return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);
}
static void Put(std::span<uint8_t> b, unsigned offset, float f) {
    const auto u=std::bit_cast<uint32_t>(f);
    for(unsigned j=0;j<4;++j)b[offset+j]=static_cast<uint8_t>(u>>(8*j));
}
int main(int argc,char** argv) {
    std::array<uint8_t,32> v{};
    Put(v,0,128.f/255.f);Put(v,4,127.f/255.f);Put(v,20,1.f);
    const auto check=[&](unsigned count,unsigned w=0,unsigned k=16){return CheckSourceSkinning(v,1,32,count,w,k);};
    assert(check(2)==SourceSkinning::Explicit);
    assert(check(1)==SourceSkinning::Invalid);
    assert(check(0)==SourceSkinning::UnboundWeights);
    assert(check(0,NoSkinLane,NoSkinLane)==SourceSkinning::Rigid);
    assert(check(1,NoSkinLane,NoSkinLane)==SourceSkinning::ImplicitSingle);
    assert(check(2,NoSkinLane,NoSkinLane)==SourceSkinning::Invalid);
    assert(check(2,NoSkinLane,16)==SourceSkinning::Invalid);
    assert(check(2,0,12)==SourceSkinning::Invalid);
    assert(check(2,0,20)==SourceSkinning::Invalid);
    assert(check(32)==SourceSkinning::Invalid);
    auto orig=v;
    Put(v,24,2.f);assert(check(2)==SourceSkinning::Invalid);v=orig; // zero-weight index
    Put(v,20,0.5f);assert(check(2)==SourceSkinning::Invalid);v=orig;
    Put(v,0,0.5f);assert(check(2)==SourceSkinning::Invalid);v=orig;
    Put(v,4,126.f/255.f);assert(check(2)==SourceSkinning::Invalid);v=orig;
    Put(v,0,std::bit_cast<float>(0x7fc00000u));assert(check(2)==SourceSkinning::Invalid);v=orig;
    assert(CheckSourceSkinning(std::span(v).first(31),1,32,2,0,16)==SourceSkinning::Invalid);
    if(argc==1)return 0;
    assert(argc==3);
    std::ifstream index(argv[1],std::ios::binary), bank(argv[2],std::ios::binary);
    assert(index&&bank);
    std::array<uint8_t,24> header{};index.read(reinterpret_cast<char*>(header.data()),header.size());
    assert(index&&U32(header.data()+12)==17143);
    std::array<unsigned,5> meshes{},vertices{};
    for(unsigned i=0;i<17143;++i){
        std::array<uint8_t,184> row{};index.read(reinterpret_cast<char*>(row.data()),row.size());assert(index);
        const auto n=U32(row.data()+24),stride=U32(row.data()+32),attrs=U32(row.data()+36),size=U32(row.data()+40),pal=U32(row.data()+44);
        const uint64_t off=uint64_t(U32(row.data()+48))|(uint64_t(U32(row.data()+52))<<32);
        std::vector<uint8_t> b(size);bank.seekg(static_cast<std::streamoff>(off));bank.read(reinterpret_cast<char*>(b.data()),size);assert(bank);
        assert(attrs>=2&&attrs<=16&&64+4*attrs+uint64_t(n)*stride<=b.size());
        unsigned w=NoSkinLane,k=NoSkinLane;
        for(unsigned j=1;j+1<attrs;++j){const auto u=b[65+4*j];if(u==1)w=12+16*(j-1);if(u==2)k=12+16*(j-1);}
        const auto result=CheckSourceSkinning(std::span(b).subspan(64+4*attrs,size_t(n)*stride),n,stride,pal,w,k);
        const auto r=static_cast<unsigned>(result);assert(r>0&&r<meshes.size());++meshes[r];vertices[r]+=n;
    }
    assert((meshes==std::array<unsigned,5>{0,16387,23,544,189}));
    assert((vertices==std::array<unsigned,5>{0,2163215,17155,118874,224225}));
    for(unsigned i=1;i<meshes.size();++i)std::cout<<i<<": "<<meshes[i]<<" meshes, "<<vertices[i]<<" vertices\n";
}
