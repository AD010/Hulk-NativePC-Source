#include "Sm3PreparedBreakablePhysics.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#ifdef HULK_STAGE_OPENSSL_TEST
#include <openssl/sha.h>
#endif
using namespace hulkpc::sm3;
#ifdef HULK_STAGE_OPENSSL_TEST
static bool Hash(std::span<const uint8_t> b,std::array<uint8_t,32>& out){return SHA256(b.data(),b.size(),out.data())!=nullptr;}
static std::vector<uint8_t> Read(const char* path){std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
#endif
int main(int argc,char** argv){
    PreparedBreakablePhysicsBank bank;
    std::vector<uint8_t> out{0x5a};PreparedPhysicsRoot root{1,2,3,4};
    auto none=[](uint32_t,uint32_t,uint32_t,uint32_t&){return false;};
    auto noHash=[](std::span<const uint8_t>,std::array<uint8_t,32>&){return false;};
    assert(!bank.Load({}, {},noHash)&&!bank.Root(1,root)&&!bank.Compose(1,none,out)&&out==std::vector<uint8_t>{0x5a});
    std::vector<uint8_t> badCanonical(PreparedPhysicsCanonicalBytes),badPrepared(PreparedPhysicsBankBytes);
    std::memcpy(badPrepared.data(),"HQDPHY1\0",8);PhysicsBankPut(badPrepared,8,1);PhysicsBankPut(badPrepared,12,818);
    assert(!bank.Load(badCanonical,badPrepared,noHash)&&!bank.Size());
#ifdef HULK_STAGE_OPENSSL_TEST
    if(argc==1)return 0;
    assert(argc==3);const auto canonical=Read(argv[1]),prepared=Read(argv[2]);assert(bank.Load(canonical,prepared,Hash));assert(bank.Size()==818);
    size_t at=16,c=0,stageCount=0,modelCount=0,changed=0,negative=0,aliases=0;
    auto same=[](uint32_t,uint32_t,uint32_t source,uint32_t& target){target=source;return true;};
    for(unsigned i=0;i<818;++i){
        const auto id=PhysicsBankWord(prepared.data()+at),n=PhysicsBankWord(prepared.data()+at+4);at+=8;
        const auto original=bank.Canonical(id),physical=bank.Physical(id);assert(original.size()==n&&physical.size()==n);
        assert(std::equal(original.begin(),original.end(),canonical.begin()+c));assert(std::equal(physical.begin(),physical.end(),prepared.begin()+at));
        auto stages=bank.Stages(id);assert(!stages.empty());assert(bank.Root(id,root));
        assert(root.sourceSkeleton==PhysicsBankWord(original.data()+116)&&root.targetSkeleton==PhysicsBankWord(physical.data()+116));
        assert(root.sourceMopp==PhysicsBankWord(original.data()+120)&&root.targetMopp==PhysicsBankWord(physical.data()+120));
        assert(bank.Compose(id,same,out)&&std::equal(out.begin(),out.end(),physical.begin(),physical.end()));
        unsigned m=0;
        for(unsigned j=0;j<stages.size();++j){const auto& s=stages[j];assert(s.sourceModel==PhysicsBankWord(original.data()+72+s.offset+44));assert(s.sourceHavok==PhysicsBankWord(original.data()+72+s.offset+48)&&s.targetHavok==PhysicsBankWord(physical.data()+72+s.offset+48));m+=bool(s.sourceModel);}
        // Modeled alias authority uses an injective transform, not real model
        // acceptance. Ensure all and only nonzero model fields are touched.
        auto modeled=[](uint32_t,uint32_t,uint32_t source,uint32_t& target){target=source^0x80000000u;return target!=0;};
        auto expected=std::vector<uint8_t>(physical.begin(),physical.end());
        for(const auto& s:stages)if(s.sourceModel){PhysicsBankPut(expected,72+s.offset+44,s.sourceModel^0x80000000u);++aliases;}
        assert(bank.Compose(id,modeled,out)&&out==expected);
        if(m){auto saved=out;assert(!bank.Compose(id,none,out)&&out==saved);++negative;
            auto zero=[](uint32_t,uint32_t,uint32_t,uint32_t& target){target=0;return true;};assert(!bank.Compose(id,zero,out)&&out==saved);++negative;
            if(m>1){auto conflict=[](uint32_t,uint32_t ordinal,uint32_t,uint32_t& target){target=ordinal+1;return true;};bool repeated=false;for(size_t a=0;a<stages.size();++a)for(size_t b=a+1;b<stages.size();++b)if(stages[a].sourceModel&&stages[a].sourceModel==stages[b].sourceModel)repeated=true;if(repeated){assert(!bank.Compose(id,conflict,out)&&out==saved);++negative;}
                bool distinct=false;for(size_t a=0;a<stages.size();++a)for(size_t b=a+1;b<stages.size();++b)if(stages[a].sourceModel&&stages[b].sourceModel&&stages[a].sourceModel!=stages[b].sourceModel)distinct=true;if(distinct){auto sameTarget=[](uint32_t,uint32_t,uint32_t,uint32_t& target){target=1;return true;};assert(!bank.Compose(id,sameTarget,out)&&out==saved);++negative;}}
        }
        stageCount+=stages.size();modelCount+=m;changed+=root.sourceSkeleton!=root.targetSkeleton;at+=n;c+=n;
    }
    assert(at==prepared.size()&&c==canonical.size()&&stageCount==1709&&modelCount==1655&&changed==6&&aliases==1655);
    const auto first=PhysicsBankWord(prepared.data()+16);auto original=bank.Canonical(first);const auto saved=std::vector<uint8_t>(original.begin(),original.end());
    for(size_t p:{size_t(0),size_t(8),size_t(12),size_t(16),size_t(20),size_t(24+116),prepared.size()-1}){auto bad=prepared;bad[p]^=1;assert(!bank.Load(canonical,bad,Hash)&&bank.Size()==818&&std::equal(saved.begin(),saved.end(),bank.Canonical(first).begin()));++negative;}
    auto bad=canonical;bad[116]^=1;assert(!bank.Load(bad,prepared,Hash));++negative;
    assert(!bank.Load(std::span<const uint8_t>(canonical).first(canonical.size()-1),prepared,Hash));++negative;
    assert(!bank.Load(canonical,std::span<const uint8_t>(prepared).first(prepared.size()-1),Hash));++negative;
    assert(!bank.Root(0,root)&&bank.Canonical(0).empty()&&bank.Physical(0).empty()&&bank.Stages(0).empty());++negative;
    std::cout<<"818 exact physics records, 1709 stages, 1655 modeled model bindings, "<<negative<<" rejected cases\n";
#else
    (void)argc;(void)argv;
#endif
}
