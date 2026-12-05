#include "Sm3OriginalViewDepth.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace hulkpc::sm3;
struct Snapshot {
    std::array<std::array<uint32_t,4>,83> slots{};
    std::array<uint8_t,83> valid{};
    bool operator==(const Snapshot&)const noexcept=default;
};
static uint32_t word(std::istream& f){
    unsigned char b[4]{};f.read(reinterpret_cast<char*>(b),4);assert(f);
    return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;
}
int main(int argc,char** argv){
    OriginalViewDepth out{};
    assert(!BuildOriginalViewDepth(0,100,1,1,out));
    assert(!BuildOriginalViewDepth(1,1,1,1,out));
    assert(!BuildOriginalViewDepth(1,100,1,0,out));
    assert(!BuildOriginalViewDepth(1,100,INFINITY,1,out));
    if(argc==1)return 0;
    assert(argc==2);
    std::ifstream f(argv[1],std::ios::binary);assert(f);
    auto n=word(f);assert(n==10000);
    unsigned rejects=0,different=0;
    for(unsigned i=0;i<n;++i){
        Snapshot a{},s{},result{};
        for(auto& v:a.slots[15])v=word(f);
        for(auto& v:a.slots[16])v=word(f);
        OriginalViewDepth expected;
        for(auto& v:expected.nearFar)v=word(f);
        for(auto& v:expected.projDepth)v=word(f);
        a.valid[15]=a.valid[16]=1;s=a;
        assert(BuildOriginalViewDepth(std::bit_cast<float>(a.slots[15][0]),std::bit_cast<float>(a.slots[15][1]),
            std::bit_cast<float>(a.slots[16][0]),std::bit_cast<float>(a.slots[16][1]),out)&&out==expected);
        result.valid[3]=1;result.slots[3][0]=123;
        assert(TranslateOriginalViewDepth(a,s,result));
        assert(result.slots[15]==expected.nearFar&&result.slots[16]==expected.projDepth);
        assert(result.slots[3][0]==123);
        for(unsigned j=0;j<83;++j)assert(bool(result.valid[j])==(j==3||j==15||j==16));
        different+=(a.slots[15]!=expected.nearFar||a.slots[16]!=expected.projDepth);
        const auto saved=result;
        for(unsigned j:{15u,16u})for(unsigned k=0;k<4;++k){
            s.slots[j][k]^=1;
            assert(!TranslateOriginalViewDepth(a,s,result)&&result==saved);
            s.slots[j][k]^=1;++rejects;
        }
        for(unsigned j:{15u,16u}){
            a.valid[j]=0;
            assert(!TranslateOriginalViewDepth(a,s,result)&&result==saved);
            a.valid[j]=1;++rejects;
        }
        // Both CPU snapshots agree but the projection reciprocal is wrong.
        a.slots[16][2]^=1;s=a;
        assert(!TranslateOriginalViewDepth(a,s,result)&&result==saved);++rejects;
        a.slots[16][2]^=1;s=a;
        // Existing source witness cannot be overwritten.
        auto conflict=result;conflict.slots[15][0]^=1;auto prev=conflict;
        assert(!TranslateOriginalViewDepth(a,s,conflict)&&conflict==prev);++rejects;
    }
    assert(f.peek()==std::char_traits<char>::eof());
    std::cout<<n<<" source instruction cases, "<<different<<" PC/source differences, "<<rejects<<" rejection cases\n";
}
