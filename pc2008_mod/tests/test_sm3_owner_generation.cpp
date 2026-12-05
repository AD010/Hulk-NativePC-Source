#include "Sm3OwnerGeneration.h"
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
int main(){
    unsigned generations=0,modes=0;
    for(unsigned c=0;c<16;++c)for(unsigned r=0;r<2;++r)for(unsigned d=0;d<2;++d){
        OwnerGeneration g{};
        const bool expected=r!=d&&((r&&c>=8&&c<=10)||(d&&(c==10||c==11)));
        assert(SelectOwnerGeneration(r!=0,d!=0,c,g)==expected);
        ++generations;
        if(!expected){assert(g.category==0);continue;}
        assert(g.category==c&&g.redirected==bool(r));
        assert(MatchesOwnerGeneration(g,g.indexBytes,g.indexSha,g.modelBytes,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes+1,g.indexSha,g.modelBytes,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes,g.indexSha,g.modelBytes+1,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes,g.modelSha,g.modelBytes,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes,g.indexSha,g.modelBytes,g.indexSha));
        auto forged=g;forged.indexBytes++;
        assert(!MatchesOwnerGeneration(forged,forged.indexBytes,forged.indexSha,forged.modelBytes,forged.modelSha));
    }
    OwnerGeneration a{},b{},c{},d{};
    assert(SelectOwnerGeneration(true,false,8,a));
    assert(SelectOwnerGeneration(true,false,9,b));
    assert(SelectOwnerGeneration(false,true,10,c));
    assert(SelectOwnerGeneration(false,true,11,d));
    assert(a.modelSha==b.modelSha&&a.indexSha!=b.indexSha);
    assert(!MatchesOwnerGeneration(c,a.indexBytes,a.indexSha,a.modelBytes,a.modelSha));
    assert(!MatchesOwnerGeneration(b,a.indexBytes,a.indexSha,a.modelBytes,a.modelSha));
    assert(!MatchesOwnerGeneration(d,c.indexBytes,c.indexSha,c.modelBytes,c.modelSha));
    assert(MatchesOwnerAuxiliary(StagePairQuickData,2679904,StagePairQuickData.sha));
    assert(MatchesOwnerAuxiliary(StagePairHavoks,7481952,StagePairHavoks.sha));
    assert(!MatchesOwnerAuxiliary(StagePairQuickData,7481952,StagePairHavoks.sha));
    assert(!MatchesOwnerAuxiliary(StagePairHavoks,7481952,StagePairQuickData.sha));
    assert(!MatchesOwnerAuxiliary(StagePairHavoks,7481953,StagePairHavoks.sha));
    for(unsigned g=0;g<16;++g)for(unsigned bits=0;bits<16;++bits){
        const bool rc=(bits&1)!=0,rr=(bits&2)!=0,oc=(bits&4)!=0,sr=(bits&8)!=0;
        const auto m=SelectOriginalDrawModes(rc,rr,oc,sr,g);
        assert(m.capture==(rc&&oc)&&m.replace==(rr&&sr&&g!=11));
        assert(m.Any()==(m.capture||m.replace));
        ++modes;
    }
    std::cout<<generations<<" generation combinations, "<<modes<<" capture/replacement combinations\n";
}
