#include "Sm3WorldTextureGeneration.h"
#include <array>
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
int main(){
    struct Pin{unsigned category;size_t bytes;std::wstring_view sha;};
    constexpr std::array<Pin,4> pins{{
        {8,379552,L"c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2"},
        {9,379552,L"3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce"},
        {10,381664,L"a5cfe50f121cc4513d940f712dc630527181b7967d9b4c8d8d36b5ba14b3dd8d"},
        {11,383216,L"4329cf04b98d7010108501770ad2be1638b96655ac2633b19ceb8e13d4a81b6f"}
    }};
    unsigned combinations=0;
    for(const auto& p:pins)for(bool direct:{false,true})for(unsigned requested=0;requested<16;++requested){
        WorldTextureGeneration out{};
        const bool expected=direct?(p.category>=10&&requested==p.category):(p.category<=10&&requested==0);
        assert(SelectWorldTextureGeneration(direct,requested,p.bytes,p.sha,out)==expected);
        if(expected){
            assert(out.category==p.category&&out.catalogSha.size()==64&&out.archiveSha.size()==64);
            assert(out.archiveBytes==(p.category==8?1452233408u:1461133856u));
            assert(out.footer==(p.category==8?0x568a78aeu:0x57124812u));
        }else assert(out.category==0);
        auto saved=out;
        assert(!SelectWorldTextureGeneration(direct,requested,p.bytes+1,p.sha,out)&&out==saved);
        assert(!SelectWorldTextureGeneration(direct,requested,p.bytes,L"invalid",out)&&out==saved);
        ++combinations;
    }
    WorldTextureGeneration a{},b{};
    assert(SelectWorldTextureGeneration(true,10,pins[2].bytes,pins[2].sha,a));
    assert(SelectWorldTextureGeneration(true,11,pins[3].bytes,pins[3].sha,b));
    assert(a.catalogSha==b.catalogSha&&a.archiveSha==b.archiveSha&&a.footer==b.footer&&a.archiveBytes==b.archiveBytes);
    std::cout<<combinations<<" texture generation combinations and 256 invalid identity cases passed\n";
}
