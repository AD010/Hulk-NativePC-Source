#include "Sm3OwnerGeneration.h"
#include <cassert>
using namespace hulkpc::sm3;
int main(){
    for(unsigned c=0;c<16;++c)for(unsigned r=0;r<2;++r)for(unsigned d=0;d<2;++d){
        OwnerGeneration g{};
        const bool expected=r!=d&&((r&&c>=8&&c<=10)||(d&&c==10));
        assert(SelectOwnerGeneration(r!=0,d!=0,c,g)==expected);
        if(!expected){assert(g.category==0);continue;}
        assert(g.category==c&&g.redirected==bool(r));
        assert(MatchesOwnerGeneration(g,g.indexBytes,g.indexSha,g.modelBytes,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes+1,g.indexSha,g.modelBytes,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes,g.indexSha,g.modelBytes+1,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes,g.modelSha,g.modelBytes,g.modelSha));
        assert(!MatchesOwnerGeneration(g,g.indexBytes,g.indexSha,g.modelBytes,g.indexSha));
    }
    OwnerGeneration a{},b{},c{};
    assert(SelectOwnerGeneration(true,false,8,a));
    assert(SelectOwnerGeneration(true,false,9,b));
    assert(SelectOwnerGeneration(false,true,10,c));
    assert(a.modelSha==b.modelSha&&a.indexSha!=b.indexSha);
    assert(!MatchesOwnerGeneration(c,a.indexBytes,a.indexSha,a.modelBytes,a.modelSha));
    assert(!MatchesOwnerGeneration(b,a.indexBytes,a.indexSha,a.modelBytes,a.modelSha));
}
