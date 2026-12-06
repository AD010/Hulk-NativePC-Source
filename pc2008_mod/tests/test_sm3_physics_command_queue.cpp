#include "Sm3PhysicsCommandQueue.h"
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
static void Word(std::vector<uint8_t>& b,uint32_t w){for(unsigned i=0;i<4;++i)b.push_back(uint8_t(w>>(8*i)));}
static void Packet(std::vector<uint8_t>& b,uint32_t cb,uint32_t size,uint32_t handle){
    Word(b,cb);Word(b,size);Word(b,handle);
    for(unsigned i=12;i<size;i+=4)Word(b,std::bit_cast<uint32_t>(float(i)));
}
int main(){
    constexpr uint32_t h2=0x00020207,h3=0x00030307;
    std::vector<uint8_t> b;
    Packet(b,0x58774e,0x54,h2);Packet(b,0x5890c5,0xd0,h3);
    Packet(b,0x58908f,0x4c,h2);Packet(b,0x58ba03,0x4c,h3);
    Packet(b,0x586f0d,0xc,h2);Packet(b,0x589215,0xc,h3);
    Word(b,0);Word(b,1);
    PhysicsCommandSegment out;
    assert(DecodePhysicsCommandSegment(b,out)&&out.rotatesBuffer&&out.commands.size()==6);
    for(unsigned i=0;i<6;++i){
        assert(out.commands[i].kind==(i<2?PhysicsCommandKind::Create:i<4?PhysicsCommandKind::Matrix:PhysicsCommandKind::Release));
        assert(out.commands[i].handle==(i%2?h3:h2));
    }
    for(unsigned i=0;i<16;++i)assert(out.commands[2].matrix[i]==std::bit_cast<uint32_t>(float(12+4*i)));
    const auto saved=out.commands;
    unsigned rejected=0;
    auto reject=[&](std::span<const uint8_t> bytes){assert(!DecodePhysicsCommandSegment(bytes,out)&&out.commands==saved&&out.rotatesBuffer);++rejected;};
    for(size_t i=0;i<b.size();++i)reject(std::span<const uint8_t>(b).first(i));
    for(size_t at:{0u,4u,8u,9u,0x54u,0x58u,0x54u+0xd0u,0x54u+0xd0u+4u,0x54u+0xd0u+8u}){
        auto bad=b;bad[at]=0xff;reject(bad);
    }
    auto bad=b;bad[10]=bad[11]=0xff;reject(bad);
    bad=b;bad.back()=1;reject(bad);
    bad=b;bad.push_back(0);reject(bad);
    bad=b;bad[0x54+0xd0+12]=0;bad[0x54+0xd0+13]=0;bad[0x54+0xd0+14]=0x80;bad[0x54+0xd0+15]=0x7f;reject(bad);
    bad=b;bad.resize(65540);reject(bad);
    std::vector<uint8_t> empty(8);assert(DecodePhysicsCommandSegment(empty,out)&&out.commands.empty()&&!out.rotatesBuffer);
    empty[4]=1;assert(DecodePhysicsCommandSegment(empty,out)&&out.commands.empty()&&out.rotatesBuffer);
    std::cout<<"6 commands; "<<rejected<<" rejected segments; 2 terminators\n";
}
