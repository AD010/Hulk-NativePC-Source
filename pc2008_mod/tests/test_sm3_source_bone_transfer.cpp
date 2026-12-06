#include "Sm3SourceBoneTransfer.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>

using namespace hulkpc::sm3;
// Test the same field contract as the original snapshot structures. The
// offline bank fixture is generated from original effect descriptors/runs.
struct Palette {
    uint32_t mesh=0x123400u,count{};
    std::array<uint16_t,BoneMatrixCapacity> bones{};
};
struct Witness {
    uint32_t effect=0xd84dc811u,ordinal=2,count{};
    std::array<EorBoneMatrix,BoneMatrixCapacity> matrices{};
};
struct Run {uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
static uint32_t Word(std::istream& in){
    std::array<uint8_t,4> b{};
    in.read(reinterpret_cast<char*>(b.data()),b.size());assert(in);
    return uint32_t(b[0])|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16)|(uint32_t(b[3])<<24);
}
static void Exercise(const BoneArrayLayout& l,const std::vector<Run>& rows){
    assert(CurrentSourceBonePass(l,std::span<const Run>(rows)));
    const BoneSlot sentinel{1,2,3,4};
    for(unsigned count=1;count<=BoneMatrixCapacity;++count){
        Palette p;p.count=count;Witness w;w.count=count;
        for(unsigned i=0;i<count;++i){
            p.bones[i]=uint16_t(121-i);
            for(unsigned j=0;j<4;++j)for(unsigned k=0;k<4;++k)
                w.matrices[i][j][k]=std::bit_cast<uint32_t>(float(i*16+j*4+k));
        }
        std::vector<BoneSlot> slots(l.slots,sentinel);
        std::vector<uint8_t> valid(l.slots,1);
        const auto source=std::span<const uint16_t>(p.bones).first(count);
        auto transfer=[&](const Palette& pp,const Witness& ww,std::span<const uint16_t> ss,
                          const BoneArrayLayout& ll,const std::vector<Run>& rr){
            return TransferSourceCurrentBones(p.mesh,pp,ww,ss,ll,std::span<const Run>(rr),slots,valid);
        };
        assert(transfer(p,w,source,l,rows));
        for(unsigned i=0;i<l.slots;++i){
            const bool active=i>=l.current&&i<l.current+4*count;
            assert(slots[i]==(active?w.matrices[(i-l.current)/4][(i-l.current)%4]:sentinel));
            assert(valid[i]==uint8_t(active||i<l.current||i>=l.previous+BoneArraySlots));
        }
        // Failure must leave the whole caller's block intact.
        const auto savedSlots=slots;const auto savedValid=valid;
        auto q=p;q.mesh+=4;assert(!transfer(q,w,source,l,rows));
        q=p;q.bones[0]=0;assert(!transfer(q,w,source,l,rows));
        q=p;q.count=0;assert(!transfer(q,w,source,l,rows));
        auto bad=w;bad.effect=1;assert(!transfer(p,bad,source,l,rows));
        bad=w;bad.ordinal=1;assert(!transfer(p,bad,source,l,rows));
        bad=w;bad.count=0;assert(!transfer(p,bad,source,l,rows));
        bad=w;bad.matrices[count-1][3][3]=0x7fc00000u;assert(!transfer(p,bad,source,l,rows));
        auto altered=rows;altered.push_back({1,2,1,l.previous,0,124,LastBoneMatsName});
        assert(!transfer(p,w,source,l,altered));
        altered=rows;altered.push_back({1,2,1,l.current,0,1,0x123u});
        assert(!transfer(p,w,source,l,altered));
        altered=rows;altered.push_back({1,2,0,0,21,124,0x456u});
        assert(!transfer(p,w,source,l,altered));
        assert(!transfer(p,w,source,{l.slots,l.current,l.previous+1},rows));
        assert(slots==savedSlots&&valid==savedValid);
        // Source span can differ even when counts match.
        std::array<uint16_t,31> other=p.bones;other[0]=0;
        assert(!transfer(p,w,std::span<const uint16_t>(other).first(count),l,rows));
        assert(slots==savedSlots&&valid==savedValid);
        // Invalid validity flag rejected without mutation.
        valid.back()=2;const auto badValid=valid;
        assert(!transfer(p,w,source,l,rows)&&slots==savedSlots&&valid==badValid);
    }
}
int main(int argc,char** argv){
    Exercise({257,2,126},{{1,2,1,2,21,124,BoneMatsName},{2,3,1,253,1,1,0xc73d1ca5u}});
    if(argc==1)return 0;
    assert(argc==2);
    std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::array<char,8> magic{};f.read(magic.data(),magic.size());assert((magic==std::array<char,8>{'B','O','N','E','F','X','0','1'}));
    const auto count=Word(f);assert(count==514);
    unsigned metal=0;
    for(unsigned i=0;i<count;++i){
        const auto effect=Word(f),ordinal=Word(f),slots=Word(f),current=Word(f),previous=Word(f),n=Word(f);
        assert(effect&&ordinal<256&&n>0&&n<=256);
        std::vector<Run> rows;rows.reserve(n);
        for(unsigned j=0;j<n;++j)rows.push_back({Word(f),Word(f),Word(f),Word(f),Word(f),Word(f),Word(f)});
        Exercise({slots,current,previous},rows);
        metal+=effect==0x1ad626d2u;
    }
    assert(metal==20&&f.peek()==std::char_traits<char>::eof());
    std::cout<<count<<" source passes, "<<count*31<<" active-palette cases, "<<metal<<" MetalCharacter passes\n";
}
