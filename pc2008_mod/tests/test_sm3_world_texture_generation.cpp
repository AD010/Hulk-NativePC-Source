#include "Sm3WorldTextureGeneration.h"
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
int main(){
    unsigned checked=0;
    for(unsigned c=8;c<=16;++c){
        OwnerGeneration g{};assert(SelectOwnerGeneration(c<10,c>=10,c,g));
        if(c>=12)assert(g.indexBytes>383216u);
        if(c>=10)assert(WorldTextureIndexReadLimit(true,c)==g.indexBytes);
        for(bool direct:{false,true})for(unsigned request=0;request<20;++request){
            WorldTextureGeneration t{};
            bool expected=direct?(c>=10&&request==c):(c<=10&&!request);
            auto limit=WorldTextureIndexReadLimit(direct,request);
            assert(SelectWorldTextureGeneration(direct,request,g.indexBytes,g.indexSha,t)==expected);
            if(expected){assert(limit>=g.indexBytes&&t.category==c&&t.catalogSha.size()==64&&t.archiveSha.size()==64);
                assert(t.archiveBytes==(c==8?1452233408u:1461133856u));assert(t.footer==(c==8?0x568a78aeu:0x57124812u));}
            else assert(t.category==0);
            auto saved=t;
            assert(!SelectWorldTextureGeneration(direct,request,g.indexBytes+1,g.indexSha,t)&&t==saved);
            assert(!SelectWorldTextureGeneration(direct,request,g.indexBytes,L"invalid",t)&&t==saved);
            ++checked;
        }
    }
    assert(WorldTextureIndexReadLimit(false,0)==381664u);
    assert(!WorldTextureIndexReadLimit(true,0)&&!WorldTextureIndexReadLimit(true,17)&&!WorldTextureIndexReadLimit(false,15));
    std::cout<<checked<<" generation combinations; exact file limits and invalid identities rejected\n";
}
