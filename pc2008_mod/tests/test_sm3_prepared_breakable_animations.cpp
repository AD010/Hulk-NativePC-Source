#include "Sm3PreparedBreakablePhysics.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <openssl/sha.h>
using namespace hulkpc::sm3;
static std::vector<uint8_t> read(const char* path){std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};}
static bool hash(std::span<const uint8_t> b,BreakableAnimDigest& d){return SHA256(b.data(),b.size(),d.data())!=nullptr;}
int main(int argc,char** argv){
    assert(argc==5);const auto canonicalBank=read(argv[3]),physicalBank=read(argv[4]);
    PreparedBreakablePhysicsBank bank;assert(bank.Load(canonicalBank,physicalBank,hash)&&bank.Size()==818);const auto q=read(argv[1]),a=read(argv[2]);std::map<uint32_t,std::span<const uint8_t>> resources;
    for(size_t p=0;p<a.size();){assert(a.size()-p>=8);const auto id=BreakableAnimWord(a,p),n=BreakableAnimWord(a,p+4);p+=8;assert(n&&n<=a.size()-p&&resources.emplace(id,std::span(a).subspan(p,n)).second);p+=n;}
    auto provider=[&](uint32_t id){auto i=resources.find(id);return i==resources.end()?std::span<const uint8_t>{}:i->second;};
    unsigned cases=0,exact=0,negative=0;for(size_t p=0;p<q.size();){
        assert(q.size()-p>=12);const auto id=BreakableAnimWord(q,p),n=BreakableAnimWord(q,p+4),m=BreakableAnimWord(q,p+8);p+=12;
        assert(n&&n<=q.size()-p);auto canonical=std::span(q).subspan(p,n);p+=n;assert(m<=q.size()-p);auto bound=std::span(q).subspan(p,m);p+=m;
        auto at=72+BreakableAnimWord(canonical,124);auto count=BreakableAnimWord(canonical,at-4);assert(count==1||count==2);
        std::vector<uint8_t> before(canonical.begin(),canonical.end());if(m){assert(m==n);before.assign(bound.begin(),bound.end());std::copy_n(canonical.begin()+at,4*count,before.begin()+at);}
        auto composed=before;assert(ApplyPreparedBreakableAnimations(id,canonical,composed,provider,hash));++cases;
        for(size_t i=0;i<n;++i)if(i<at||i>=at+4*count)assert(composed[i]==before[i]);
        if(m){assert(std::equal(composed.begin(),composed.end(),bound.begin()));++exact;
            auto model=[&](uint32_t qd,uint32_t stage,uint32_t source,uint32_t& native){
                auto stages=bank.Stages(qd);if(qd!=id||stage>=stages.size()||source!=stages[stage].sourceModel)return false;
                native=BreakableAnimWord(bound,72+stages[stage].offset+44);return native!=0;};
            std::vector<uint8_t> actual{0x99};assert(bank.ComposeWithAnimations(id,model,provider,hash,actual));
            assert(std::equal(actual.begin(),actual.end(),bound.begin(),bound.end()));
            auto missing=[](uint32_t){return std::span<const uint8_t>{};};auto saved=actual;
            assert(!bank.ComposeWithAnimations(id,model,missing,hash,actual)&&actual==saved);
        }
        auto corrupted=before;corrupted[124]^=4;auto saved=corrupted;assert(!ApplyPreparedBreakableAnimations(id,canonical,corrupted,provider,hash)&&corrupted==saved);++negative;
        corrupted=before;corrupted[at]^=1;saved=corrupted;assert(!ApplyPreparedBreakableAnimations(id,canonical,corrupted,provider,hash)&&corrupted==saved);++negative;
        auto badCanonical=std::vector<uint8_t>(canonical.begin(),canonical.end());badCanonical[76]^=1;corrupted=before;assert(!ApplyPreparedBreakableAnimations(id,badCanonical,corrupted,provider,hash)&&corrupted==before);++negative;
        corrupted=before;assert(!ApplyPreparedBreakableAnimations(1,canonical,corrupted,provider,hash)&&corrupted==before);++negative;
        if(BreakableAnimWord(canonical,at)){
            auto missing=[](uint32_t){return std::span<const uint8_t>{};};corrupted=before;assert(!ApplyPreparedBreakableAnimations(id,canonical,corrupted,missing,hash)&&corrupted==before);++negative;
            std::vector<uint8_t> wrong;auto wrongProvider=[&](uint32_t k){auto data=provider(k);wrong.assign(data.begin(),data.end());wrong[0]^=1;return std::span<const uint8_t>(wrong);};
            assert(!ApplyPreparedBreakableAnimations(id,canonical,corrupted,wrongProvider,hash)&&corrupted==before);++negative;
        }
    }
    unsigned all=0;for(size_t p=16;p<physicalBank.size();){
        assert(physicalBank.size()-p>=8);auto id=BreakableAnimWord(physicalBank,p),n=BreakableAnimWord(physicalBank,p+4);p+=8;assert(n<=physicalBank.size()-p);p+=n;
        // Identity model callback is for serialization tests only, not model authority.
        auto identity=[](uint32_t,uint32_t,uint32_t source,uint32_t& native){native=source;return source!=0;};
        std::vector<uint8_t> old,now;assert(bank.Compose(id,identity,old)&&bank.ComposeWithAnimations(id,identity,provider,hash,now));
        auto c=bank.Canonical(id);auto offset=BreakableAnimWord(c,124);if(!offset)assert(old==now);
        else{const size_t start=72+offset,end=start+4*BreakableAnimWord(c,start-4);for(size_t i=0;i<old.size();++i)if(i<start||i>=end)assert(old[i]==now[i]);}++all;
    }
    assert(all==818);std::cout<<all<<" complete typed serialization routes; ";
    assert(cases==14&&exact==5&&negative==82&&resources.size()==13);std::cout<<cases<<" source animation arrays, "<<exact<<" actual integrated QDs, "<<negative<<" rejected corrupt cases\n";
}
