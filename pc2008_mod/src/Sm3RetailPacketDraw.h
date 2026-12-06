#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace hulkpc::sm3 {
// Exact 5d6f8d consumer -> 5da7a5 -> 5def4f -> D3D9 DrawIndexedPrimitive.
// Entry ESP includes the D3D9 return address (5def78). EBP is the
// consumer's unchanged frame; EBX is its active sorted-list iterator.
// Requires the original unpatched CALL chain. The existing DrawShim2
// wrapper inserts frames and therefore must NOT use this stack decoder.
// Only authenticated retail code, original render thread and live objects
// are admissible. This is an observation, not a lifetime or shader proof.
struct RetailPacketDraw {
    std::array<uint32_t,18> stack{};
    std::array<uint32_t,7> iterator{};
    std::array<uint32_t,3> queue{};
    std::array<uint32_t,2> entry{};
    std::array<uint32_t,8> packet{};
    uint8_t packetFlag{};
    uint32_t material{},renderer{},wrapper{},device{},deviceVtable{},drawTarget{};
    uint32_t vertexCount{},indexCount{},stride{},vertexBytes{};
    bool operator==(const RetailPacketDraw&)const noexcept=default;
};

template<class Reader>
bool ReadRetailPacketDraw(Reader&& read,uint32_t esp,uint32_t ebp,uint32_t ebx,
                          RetailPacketDraw& out){
    auto at=[&](uint32_t base,uint64_t offset,void* dest,size_t bytes){
        return base>=0x10000u&&offset<=0xffffffffu-base&&bytes&&
               bytes-1<=0xffffffffu-base-offset&&read(base+static_cast<uint32_t>(offset),dest,bytes);
    };
    auto word=[&](uint32_t base,uint64_t offset,uint32_t& v){return at(base,offset,&v,4);};
    auto ptr=[](uint32_t p){return p>=0x10000u&&!(p&3u);};
    if(ebp<0x10094u||esp!=ebp-0x94u||!ptr(esp)||!ptr(ebx))return false;
    auto capture=[&](RetailPacketDraw& v){
        auto& s=v.stack;auto& it=v.iterator;auto& q=v.queue;
        if(!at(esp,0,s.data(),sizeof(s))||s[0]!=0x5def78u||s[10]!=0x5da7e5u||
           s[16]!=0x5d6feeu||s[2]!=4||s[3]||s[4]||s[6]||
           s[11]!=4||s[12]||s[13]!=s[7]||s[8]!=s[17]||
           !ptr(s[8])||!ptr(s[9])||!ptr(s[14])||!ptr(s[15])||
           !at(ebx,0,it.data(),sizeof(it))||it[1]!=s[15]||!ptr(it[0])||
           !at(it[0],0,q.data(),sizeof(q))||!ptr(q[2])||!q[0]||q[1]>q[0]||
           it[3]>it[4]||it[4]>=q[1]||uint64_t(q[0])*8>0x100000000ull-q[2]||
           !at(q[2],uint64_t(it[3])*8,v.entry.data(),sizeof(v.entry))||
           v.entry[0]!=it[2]||v.entry[1]!=it[1]||(it[2]&it[5])!=it[6])return false;
        // Native packet tail +21..23 is unwritten padding, not state.
        if(!at(it[1],0,v.packet.data(),sizeof(v.packet))||!at(it[1],32,&v.packetFlag,1)||
           v.packet[5]!=s[9]||!ptr(v.packet[0]))return false;
        uint32_t vt=0,material=0;
        if(!word(v.packet[0],0,vt)||vt!=0x007fccdcu||!word(v.packet[0],0xc,v.material)||
           !ptr(v.material)||!word(ebp,0x14,material)||material!=v.material||
           !word(s[9],0,vt)||vt!=0x008021a8u||!word(s[9],0xc,v.vertexCount)||
           !word(s[9],0x10,v.indexCount)||v.vertexCount<3||v.vertexCount>65535||
           !v.indexCount||v.indexCount%3||v.indexCount/3!=s[7])return false;
        if(!word(0x85b1a0u,0,v.renderer)||!ptr(v.renderer)||!word(v.renderer,0x380,v.wrapper)||v.wrapper!=s[8]||
           !word(v.wrapper,0,v.device)||!ptr(v.device)||v.device!=s[1]||
           !word(v.device,0,v.deviceVtable)||!ptr(v.deviceVtable)||
           !word(v.deviceVtable,0x148,v.drawTarget)||v.drawTarget<0x10000u)return false;
        // Original setters store these three embedded resource addresses.
        uint32_t index=0,vertex=0,decl=0;
        if(!word(v.wrapper,0x14,index)||uint64_t(s[9])+0x24!=index||
           !word(v.wrapper,0x10,vertex)||uint64_t(s[9])+0x3c!=vertex||
           !word(v.wrapper,0xc,decl)||uint64_t(s[9])+0x50!=decl||
           !word(v.wrapper,0x18,v.stride)||!v.stride||!word(decl,8,vt)||vt!=v.stride||
           !word(vertex,0xc,v.vertexBytes)||v.vertexBytes%v.stride||
           v.vertexBytes/v.stride!=s[5]||s[5]!=v.vertexCount)return false;
        return true;
    };
    RetailPacketDraw a{},b{};
    if(!capture(a)||!capture(b)||a!=b)return false;
    out=a;return true;
}
}
