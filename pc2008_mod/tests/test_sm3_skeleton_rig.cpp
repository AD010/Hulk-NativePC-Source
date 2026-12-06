#include "Sm3SourceBoneTransfer.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
using Hash=std::array<uint8_t,32>;
static bool Digest(std::span<const uint8_t> b,Hash& h){
#ifdef HULK_STAGE_OPENSSL_TEST
    return SHA256(b.data(),b.size(),h.data())!=nullptr;
#else
    // Synthetic-only digest seam; original corpus requires OpenSSL.
    h={};for(size_t i=0;i<b.size();++i)h[i%h.size()]^=b[i];return true;
#endif
}
static std::vector<uint8_t> Make(bool big){
    std::vector<uint8_t> b{'r','i','g',0};
    auto u=[&](uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(uint8_t(v>>(8*(big?3-i:i))));};
    u(1);u(0xffffffffu);u(0);for(unsigned i=0;i<7;++i)u(i);b.push_back(0);
    for(unsigned i=0;i<32;++i){u(i);}
    b.push_back('b');b.push_back(0);
    for(unsigned i=0;i<5;++i){u(i);}
    u(0);return b;
}
struct Palette {uint32_t mesh=0x10000u,count=1;std::array<uint16_t,31> bones{};};
struct Witness {uint32_t effect=0xd84dc811u,ordinal=2,count=1;std::array<EorBoneMatrix,31> matrices{};};
struct Run {uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
static void Synthetic(){
    auto pc=Make(false),source=Make(true);const auto key=SkeletonNameKey("rig");
    Hash ph{},sh{};assert(Digest(pc,ph)&&Digest(source,sh));
    ExactSkeletonRig rig;assert(rig.Authenticate(key,key,pc,source,ph,sh,Digest));
    std::array<uint16_t,1> palette{0};assert(rig.Matches(key,key,palette));
    Palette p;Witness w;const std::array<Run,1> runs{{{1,2,1,2,21,124,BoneMatsName}}};
    std::array<BoneSlot,257> slots{};std::array<uint8_t,257> valid{};
    assert(TransferSourceCurrentBonesForRig(rig,key,key,p.mesh,p,w,palette,{257,2,126},std::span<const Run>(runs),slots,valid));
    assert(valid[2]==1&&valid[5]==1&&valid[6]==0&&valid[126]==0);
    assert(!TransferSourceCurrentBonesForRig(rig,key+1,key,p.mesh,p,w,palette,{257,2,126},std::span<const Run>(runs),slots,valid));
    palette[0]=1;assert(!rig.Matches(key,key,palette));palette[0]=0;
    auto wrong=source;wrong[19]^=1;Hash wh{};assert(Digest(wrong,wh));
    assert(!rig.Authenticate(key,key,pc,wrong,ph,wh,Digest)&&!rig.Matches(key,key,palette));
    assert(!rig.Authenticate(key,key,pc,source,sh,ph,Digest));
    SkeletonRigState state;
    for(size_t i=0;i<source.size();++i)assert(!DecodeSkeletonRig(std::span(source).first(i),SkeletonEndian::Big,key,state));
    auto bad=source;bad.push_back(0);assert(!DecodeSkeletonRig(bad,SkeletonEndian::Big,key,state));
    bad=source;bad[8]=0;assert(!DecodeSkeletonRig(bad,SkeletonEndian::Big,key,state));
}
#ifdef HULK_STAGE_OPENSSL_TEST
static uint32_t Word(std::istream& f){std::array<uint8_t,4>b{};f.read(reinterpret_cast<char*>(b.data()),4);assert(f);return uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);}
struct Record {Hash hash{};std::vector<uint8_t> raw;SkeletonRigState state;};
#endif
int main(int argc,char** argv){
    Synthetic();if(argc==1)return 0;
#ifndef HULK_STAGE_OPENSSL_TEST
    (void)argv;return 2;
#else
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::array<char,8> magic{};f.read(magic.data(),8);assert((magic==std::array<char,8>{'R','I','G','F','I','X','0','1'}));
    assert(Word(f)==100&&Word(f)==119);
    std::array<std::map<uint32_t,Record>,2> sides;
    std::array<unsigned,2> bones{};
    for(unsigned side=0;side<2;++side)for(unsigned i=0;i<(side?119u:100u);++i){
        const auto key=Word(f),n=Word(f);assert(n>=29&&n<=(4u<<20));Record r;
        f.read(reinterpret_cast<char*>(r.hash.data()),32);r.raw.resize(n);f.read(reinterpret_cast<char*>(r.raw.data()),n);assert(f);
        Hash hash{};assert(Digest(r.raw,hash)&&hash==r.hash);
        assert(DecodeSkeletonRig(r.raw,side?SkeletonEndian::Big:SkeletonEndian::Little,key,r.state));
        bones[side]+=static_cast<unsigned>(r.state.bones.size());assert(sides[side].emplace(key,std::move(r)).second);
    }
    assert((bones==std::array<unsigned,2>{3749,3885}));assert(f.peek()==std::char_traits<char>::eof());
    unsigned shared=0,identical=0,empty=0,different=0;
    for(const auto& [key,p]:sides[0]){
        auto i=sides[1].find(key);if(i==sides[1].end())continue;++shared;const auto& x=i->second;
        const bool equal=p.state.bones==x.state.bones;ExactSkeletonRig rig;
        const bool accepted=rig.Authenticate(key,key,p.raw,x.raw,p.hash,x.hash,Digest);
        assert(accepted==(equal&&!p.state.bones.empty()));
        if(equal){++identical;empty+=p.state.bones.empty();}else ++different;
        if(key==0x0dca625cu||key==0x7527206cu)assert(!accepted&&p.state.bones.size()==123&&x.state.bones.size()==123);
        if(key==0xdabaec09u)assert(accepted&&rig.Count()==2);
    }
    assert(shared==97&&identical==56&&different==41);
    std::cout<<"219 records, "<<shared<<" shared, "<<identical<<" equal bone states ("<<empty<<" empty), "<<different<<" different\n";
#endif
}
