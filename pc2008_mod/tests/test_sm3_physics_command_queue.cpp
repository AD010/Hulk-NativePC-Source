#include "Sm3PhysicsCommandQueue.h"
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
static void Word(std::vector<uint8_t>& b,uint32_t w){for(unsigned i=0;i<4;++i)b.push_back(uint8_t(w>>(8*i)));}
static void Packet(std::vector<uint8_t>& b,uint32_t cb,uint32_t size,uint32_t handle){
    Word(b,cb);Word(b,size);Word(b,handle);
    for(unsigned i=12;i<size;i+=4)Word(b,std::bit_cast<uint32_t>(float(i+cb)));
}
static void SetWord(std::vector<uint8_t>& b,size_t off,uint32_t w){for(unsigned i=0;i<4;++i)b.at(off+i)=uint8_t(w>>(8*i));}
int main(){
    constexpr uint32_t h2=0x00020207,h3=0x00030307;
    constexpr std::array<uint32_t,8> callbacks{0x58774e,0x5890c5,0x589059,0x58b9d0,0x58908f,0x58ba03,0x586f0d,0x589215};
    constexpr std::array<uint32_t,8> sizes{0x54,0xd0,0x54,0xd0,0x4c,0x4c,0xc,0xc};
    std::vector<uint8_t> b;std::array<size_t,8> offsets{};
    for(unsigned i=0;i<8;++i){offsets[i]=b.size();Packet(b,callbacks[i],sizes[i],i%2?h3:h2);}
    Word(b,0);Word(b,1);
    PhysicsCommandSegment out;
    assert(DecodePhysicsCommandSegment(b,out)&&out.rotatesBuffer&&out.commands.size()==8);
    for(unsigned i=0;i<8;++i){
        const auto& c=out.commands[i];
        assert(c.kind==(i<2?PhysicsCommandKind::Create:i<4?PhysicsCommandKind::Replace:i<6?PhysicsCommandKind::Matrix:PhysicsCommandKind::Release));
        assert(c.handle==(i%2?h3:h2)&&c.callback==callbacks[i]);
        PhysicsCommand packet;
        const auto input=std::span<const uint8_t>(b).subspan(offsets[i],sizes[i]);
        assert(DecodePhysicsCommandPacket(input,packet)&&packet==c);
        for(size_t j=0;j<input.size();++j)assert(!DecodePhysicsCommandPacket(input.first(j),packet)&&packet==c);
        assert(!DecodePhysicsCommandPacket(std::span<const uint8_t>(b).subspan(offsets[i],sizes[i]+1),packet)&&packet==c);
        assert(c.recordWordCount==(i<4?(i%2?48u:18u):0u));
        for(unsigned j=0;j<c.recordWords.size();++j)assert(c.recordWords[j]==(j<c.recordWordCount?PhysicsQueueWord(b,offsets[i]+(i%2?16u:12u)+4*j):0u));
        for(unsigned j=0;j<16;++j)assert(c.matrix[j]==(i<6?PhysicsQueueWord(b,offsets[i]+(i<4?16u:12u)+4*j):0u));
    }
    const auto saved=out.commands;
    unsigned rejected=0;
    auto reject=[&](std::span<const uint8_t> bytes){assert(!DecodePhysicsCommandSegment(bytes,out)&&out.commands==saved&&out.rotatesBuffer);++rejected;};
    for(size_t i=0;i<b.size();++i)reject(std::span<const uint8_t>(b).first(i));
    for(unsigned i=0;i<8;++i){
        const size_t off=offsets[i];auto bad=b;SetWord(bad,off,0xffffffffu);reject(bad);
        bad=b;SetWord(bad,off+4,sizes[i]+4);reject(bad);
        bad=b;bad[off+8]=10;reject(bad);
        bad=b;bad[off+9]=1;reject(bad);
        bad=b;bad[off+10]=bad[off+11]=0xff;reject(bad);
        if(i<6)for(unsigned lane=0;lane<16;++lane){bad=b;SetWord(bad,off+(i<4?16u:12u)+4*lane,0x7f800000u);reject(bad);}
    }
    auto bad=b;bad.back()=1;reject(bad);
    bad=b;bad.push_back(0);reject(bad);
    bad=b;bad.resize(65540);reject(bad);
    // The unused header word in type 3 is not a resource pointer or float.
    bad=b;SetWord(bad,offsets[1]+12,0x7fc00000u);
    assert(DecodePhysicsCommandSegment(bad,out)&&out.commands==saved);
    std::vector<uint8_t> empty(8);assert(DecodePhysicsCommandSegment(empty,out)&&out.commands.empty()&&!out.rotatesBuffer);
    empty[4]=1;assert(DecodePhysicsCommandSegment(empty,out)&&out.commands.empty()&&out.rotatesBuffer);
    // The three additional type-3 writers have no matrix payload.
    std::vector<uint8_t> extra;
    Packet(extra,0x586fad,0x10,h3);Packet(extra,0x58ba36,0x18,h3);Packet(extra,0x58ba7c,0x10,h3);
    Word(extra,0);Word(extra,0);
    assert(DecodePhysicsCommandSegment(extra,out)&&out.commands.size()==3&&!out.rotatesBuffer);
    assert(out.commands[0].kind==PhysicsCommandKind::SetResource9c&&out.commands[0].auxiliaryCount==1);
    assert(out.commands[1].kind==PhysicsCommandKind::SetPair&&out.commands[1].auxiliaryCount==3);
    assert(out.commands[2].kind==PhysicsCommandKind::SetScalar&&out.commands[2].auxiliaryCount==1);
    for(const auto& c:out.commands)assert(!c.recordWordCount&&c.matrix==PhysicsObjectMatrix{});
    const auto old=out.commands;unsigned extraRejected=0;
    auto fail=[&](std::span<const uint8_t> in){assert(!DecodePhysicsCommandSegment(in,out)&&out.commands==old);++extraRejected;};
    for(size_t i=0;i<extra.size();++i)fail(std::span<const uint8_t>(extra).first(i));
    for(size_t off:{0u,16u,40u}){auto x=extra;x[off+9]=2;fail(x);x=extra;SetWord(x,off+4,12);fail(x);}
    for(size_t off:{32u,36u,52u}){auto x=extra;SetWord(x,off,0x7fc00000u);fail(x);}
    auto opaque=extra;SetWord(opaque,12,0x7fc00000u);SetWord(opaque,28,0x7fc00000u);
    assert(DecodePhysicsCommandSegment(opaque,out)&&out.commands[0].auxiliary[0]==0x7fc00000u&&out.commands[1].auxiliary[0]==0x7fc00000u);
    std::cout<<"3 auxiliary commands; "<<extraRejected<<" invalid auxiliary segments\n";
    std::cout<<"8 commands; "<<rejected<<" rejected segments; 2 terminators\n";
}
