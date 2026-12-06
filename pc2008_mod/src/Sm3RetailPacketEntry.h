#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace hulkpc::sm3 {
// 5d6fe9 CALL entry: EBP-54h = return and renderer argument.
// Capture before DrawShim2 adds frames. Unlike the unpatched COM-stack
// diagnostic this can be re-read while CallGeometry2 owns the native stack.
struct RetailPacketEntry {
    uint32_t esp{},frame{},iteratorAddress{},packetAddress{},mesh{},shader{};
    std::array<uint32_t,2> stack{};
    std::array<uint32_t,7> iterator{};
    std::array<uint32_t,3> queue{};
    std::array<uint32_t,2> entry{};
    std::array<uint32_t,8> packet{};
    uint8_t packetFlag{};
    uint32_t material{},effect{},renderer{},wrapper{},device{},vertices{},indices{};
    bool operator==(const RetailPacketEntry&)const noexcept=default;
};

template<class Reader>
bool ReadRetailPacketEntry(Reader&& read,uint32_t esp,uint32_t frame,uint32_t iterator,
                           uint32_t packet,uint32_t mesh,uint32_t shader,RetailPacketEntry& out) noexcept {
    auto at=[&](uint32_t base,uint64_t offset,void* dest,size_t bytes){
        return base>=0x10000u&&offset<=0xffffffffu-base&&bytes&&
               bytes-1<=0xffffffffu-base-offset&&read(base+static_cast<uint32_t>(offset),dest,bytes);
    };
    auto word=[&](uint32_t base,uint64_t offset,uint32_t& v){return at(base,offset,&v,4);};
    auto ptr=[](uint32_t p){return p>=0x10000u&&!(p&3u);};
    if(frame<0x10054u||esp!=frame-0x54u||!ptr(esp)||!ptr(iterator)||!ptr(packet)||!ptr(mesh)||!ptr(shader))return false;
    auto capture=[&](RetailPacketEntry& v){
        v.esp=esp;v.frame=frame;v.iteratorAddress=iterator;v.packetAddress=packet;v.mesh=mesh;v.shader=shader;
        auto& it=v.iterator;auto& q=v.queue;
        if(!at(esp,0,v.stack.data(),sizeof(v.stack))||v.stack[0]!=0x5d6feeu||!ptr(v.stack[1])||
           !at(iterator,0,it.data(),sizeof(it))||it[1]!=packet||!ptr(it[0])||
           !at(it[0],0,q.data(),sizeof(q))||!ptr(q[2])||!q[0]||q[1]>q[0]||
           it[3]>it[4]||it[4]>=q[1]||uint64_t(q[0])*8>0x100000000ull-q[2]||
           !at(q[2],uint64_t(it[3])*8,v.entry.data(),sizeof(v.entry))||
           v.entry[0]!=it[2]||v.entry[1]!=packet||(it[2]&it[5])!=it[6]||
           !at(packet,0,v.packet.data(),sizeof(v.packet))||!at(packet,32,&v.packetFlag,1)||
           v.packet[5]!=mesh||!ptr(v.packet[0]))return false;
        uint32_t vt=0,item=0;
        if(!word(v.packet[0],0,vt)||vt!=0x007fccdcu||!word(v.packet[0],0xc,v.material)||!ptr(v.material)||
           !word(frame,0x14,item)||item!=v.material||!word(shader,0x30,v.effect)||!ptr(v.effect)||
           !word(mesh,0,vt)||vt!=0x008021a8u||!word(mesh,0xc,v.vertices)||v.vertices<3||v.vertices>65535||
           !word(mesh,0x10,v.indices)||!v.indices||v.indices%3||
           !word(0x85b1a0u,0,v.renderer)||!ptr(v.renderer)||!word(v.renderer,0x380,v.wrapper)||v.wrapper!=v.stack[1]||
           !word(v.wrapper,0,v.device)||!ptr(v.device))return false;
        return true;
    };
    RetailPacketEntry a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a;return true;
}

// Call only inside the same synchronous geometry scope. The exact D3D9
// binding/COM checks remain separate. No claim about pointer lifetime,
// matrices, source shader inputs or other original consumer sites.
template<class Reader>
bool VerifyRetailPacketEntry(Reader&& read,const RetailPacketEntry& before,uint32_t mesh,uint32_t wrapper,
                             uint32_t shader,uint32_t material,uint32_t light,uint32_t device,
                             uint32_t vertices,uint32_t triangles) noexcept {
    if(!before.esp||before.mesh!=mesh||before.wrapper!=wrapper||before.shader!=shader||
       before.material!=material||before.packet[3]!=light||before.device!=device||
       before.vertices!=vertices||before.indices/3!=triangles)return false;
    RetailPacketEntry now{};
    return ReadRetailPacketEntry(read,before.esp,before.frame,before.iteratorAddress,before.packetAddress,
                                 mesh,shader,now)&&now==before;
}
}
