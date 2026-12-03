#pragma once
// Native HSM3GEO1 geometry window. Header and every vertex/index are bounded.
// A caller must additionally authenticate the record SHA and prove its
// original mesh/surface ownership before drawing it in the game.
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace hulkpc::sm3 {
struct GeometryAttribute {
    uint8_t usage{},index{},components{};
    uint16_t offset{};
    bool ordinal{};
};
struct GeometryView {
    std::array<uint8_t,32> source{};
    uint32_t model{},sourceOffset{},vertexCount{},indexCount{},stride{},attributeCount{};
    std::array<GeometryAttribute,16> attributes{};
    std::span<const uint8_t> vertices,indices;
};
inline uint32_t GeoU32(const uint8_t* p)noexcept{
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
inline uint16_t GeoU16(const uint8_t* p)noexcept{
    return uint16_t(uint16_t(p[0])|(uint16_t(p[1])<<8));
}
inline bool ParseGeometry(std::span<const uint8_t> b,GeometryView& out)noexcept{
    constexpr size_t header=64;
    if(b.size()<header||std::memcmp(b.data(),"HSM3GEO1",8))return false;
    GeometryView v;std::memcpy(v.source.data(),b.data()+8,32);
    v.model=GeoU32(b.data()+40);v.sourceOffset=GeoU32(b.data()+44);
    v.vertexCount=GeoU32(b.data()+48);v.indexCount=GeoU32(b.data()+52);
    v.stride=GeoU32(b.data()+56);v.attributeCount=GeoU32(b.data()+60);
    if(!v.model||!v.sourceOffset||v.vertexCount<3||v.vertexCount>65535||v.indexCount<3||
       v.indexCount>65535||v.indexCount%3||v.indexCount<v.vertexCount/2||v.indexCount>64u*v.vertexCount||
       v.attributeCount<2||v.attributeCount>16||v.stride!=16u*(v.attributeCount-1))return false;
    const size_t start=header+4u*v.attributeCount,vertices=size_t(v.vertexCount)*v.stride;
    const size_t indices=size_t(v.indexCount)*2;
    if(start+vertices+indices!=b.size())return false;
    uint32_t native=0,source=0;std::array<std::array<bool,16>,14> used{};
    for(uint32_t i=0;i<v.attributeCount;++i){
        const auto* p=b.data()+header+i*4;
        const uint8_t t=p[0],u=p[1],j=p[2],end=p[3];
        if(u>=used.size()||j>=used[u].size()||used[u][j])return false;
        used[u][j]=true;
        uint8_t components=4;bool ordinal=false;uint32_t width=4;
        if(i==0){
            if(t!=2||u||j||end!=12)return false;
            components=3;width=12;
        }else if(i+1==v.attributeCount){
            if(t||u!=5||end)return false;
            components=1;ordinal=true;
        }else if(t==0x2e&&u==5&&j<8){
            width=8;
        }else if(!((t==0x10&&j==0&&(u==1||u==3||u==6||u==10))||
                    (t==0x11&&u==2&&j==0)))return false;
        if(!ordinal&&(end!=source+width||end>192))return false;
        source+=width;
        if(source>192||native+4u*components>v.stride)return false;
        v.attributes[i]={u,j,components,static_cast<uint16_t>(native),ordinal};native+=4u*components;
    }
    if(native!=v.stride)return false;
    v.vertices=b.subspan(start,vertices);v.indices=b.subspan(start+vertices,indices);
    for(uint32_t i=0;i<v.vertexCount;++i){
        const auto* p=v.vertices.data()+size_t(i)*v.stride;
        for(uint32_t j=0;j<v.stride;j+=4){
            const auto value=std::bit_cast<float>(GeoU32(p+j));
            if(!std::isfinite(value)||(j<12&&std::abs(value)>1e6f))return false;
            if(j==v.stride-4&&value!=float(i%16384u))return false;
        }
        for(uint32_t j=1;j+1<v.attributeCount;++j){
            const auto& a=v.attributes[j];
            for(uint32_t k=0;k<4;++k){
                const auto value=std::bit_cast<float>(GeoU32(p+a.offset+4*k));
                if((a.usage==3||a.usage==6)&&(value<-1||value>1))return false;
                if((a.usage==1||a.usage==10)&&(value<0||value>1))return false;
                if(a.usage==2&&(value<0||value>255||std::floor(value)!=value))return false;
            }
        }
    }
    uint32_t maximum=0;
    for(uint32_t i=0;i<v.indexCount;++i){
        const uint32_t index=GeoU16(v.indices.data()+2u*i);
        if(index>=v.vertexCount)return false;
        if(index>maximum)maximum=index;
    }
    if(maximum!=v.vertexCount-1)return false;
    out=v;return true;
}
}
