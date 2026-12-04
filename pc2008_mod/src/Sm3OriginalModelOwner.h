#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <limits>
#include <vector>
#include <string>
#include <utility>

namespace hulkpc::sm3 {
// Original retail x86 ERModel +0x200 group array (stride 0x38), +0x2c0
// material table (pointer array at +8). Each group contains a 0xc-byte
// mesh owner record: mesh at +0, authored material ordinal at +8.
// Evidence: 005b3706, 005b365d, 005e60ce, 005e67ea, 005dd67c, 005e68b9.
struct OriginalModelMeshOwner {
    uint32_t model{},modelId{},group{},meshOrdinal{},surfaceOrdinal{},
        mesh{},surface{},surfaceNameHash{},materialObject{},triangles{},vertices{};
    bool operator==(const OriginalModelMeshOwner&)const noexcept=default;
};
inline uint32_t OriginalModelNameCrc(const std::string& name) noexcept {
    uint32_t crc=0xffffffffu;
    for(unsigned char c:name){
        if(c>='a'&&c<='z')c=static_cast<unsigned char>(c-32);
        crc^=c;
        for(unsigned i=0;i<8;++i)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    return ~crc;
}
template<class Reader> class OriginalModelReader {
    Reader& read_;
    bool Read(uint32_t a,void* p,size_t n)const {
        return a>=0x10000u&&n&&n-1<=0xffffffffu-a&&read_(a,p,n);
    }
    bool At(uint32_t a,uint32_t o,void* p,size_t n)const {
        return a>=0x10000u&&o<=0xffffffffu-a&&Read(a+o,p,n);
    }
    bool Word(uint32_t a,uint32_t o,uint32_t& v)const{return At(a,o,&v,4);}
    struct Array {uint32_t encoded{},count{},capacity{},data{};};
    bool ReadArray(uint32_t a,uint32_t o,uint32_t max,Array& x)const {
        std::array<uint32_t,3> h{};
        if(!At(a,o,h.data(),sizeof(h))||h[1]>h[2]||h[2]>max)return false;
        Array v{h[0],h[1],h[2],0};
        if(v.count){
            if(v.encoded&1u)v.data=v.encoded&~1u;
            else if(!Word(v.encoded,0,v.data))return false;
            if(v.data<0x10000u||(v.data&3u))return false;
        }
        x=v;return true;
    }
    bool SameArray(uint32_t a,uint32_t o,uint32_t max,const Array& x)const {
        Array y{};
        return ReadArray(a,o,max,y)&&x.encoded==y.encoded&&x.count==y.count&&
            x.capacity==y.capacity&&x.data==y.data;
    }
    bool Name(uint32_t a,uint32_t& id)const {
        uint32_t h=0,p=0;
        if(!Word(a,4,h))return false;
        // Native string accessor 00604530 distinguishes short allocation,
        // direct tagged memory and indirect allocation. Bit 1 set is direct.
        if(h&2u)p=h;
        else if(h&1u)p=h&~1u;
        else if(!Word(h,0,p))return false;
        std::string n;n.reserve(128);
        for(unsigned i=0;i<=128;++i){
            char c=0;if(!At(p,i,&c,1))return false;
            if(!c){
                if(n.empty())return false;
                id=OriginalModelNameCrc(n);
                uint32_t h2=0;return id&&Word(a,4,h2)&&h2==h;
            }
            const unsigned char u=static_cast<unsigned char>(c);
            if(u<32||u>126||i==128)return false;
            n.push_back(c);
        }
        return false;
    }
    bool Root(uint32_t a,uint32_t& id,uint32_t& table,Array& groups,Array& surfaces)const {
        uint32_t v=0;
        return Word(a,0,v)&&v==0x007fd078u&&Name(a,id)&&Word(a,0x2c0,table)&&
            Word(table,0,v)&&v==0x007fadb8u&&ReadArray(a,0x200,10000,groups)&&
            ReadArray(table,8,1024,surfaces);
    }
    bool Entry(uint32_t model,uint32_t id,uint32_t group,uint32_t meshOrdinal,
               const Array& groups,const Array& surfaces,OriginalModelMeshOwner& out)const {
        if(group>=groups.count)return false;
        const uint64_t ga=uint64_t(groups.data)+uint64_t(group)*0x38;
        if(ga>0xffffffffu)return false;
        Array meshes{};
        if(!ReadArray(uint32_t(ga),0,10000,meshes)||meshOrdinal>=meshes.count)return false;
        const uint64_t ma=uint64_t(meshes.data)+uint64_t(meshOrdinal)*0xc;
        if(ma>0xffffffffu)return false;
        std::array<uint32_t,3> r{};
        if(!Read(uint32_t(ma),r.data(),sizeof(r))||r[2]>=surfaces.count)return false;
        uint32_t surface=0,v=0,mat=0,hash=0,indices=0,verts=0;
        if(!Word(surfaces.data,r[2]*4,surface)||!Word(surface,0,v)||v!=0x007fccdcu||
           !Word(surface,0xc,mat)||mat<0x10000u||!Word(surface,0x24,hash)||!hash||
           !Word(r[0],0,v)||v!=0x008021a8u||!Word(r[0],0x10,indices)||
           !indices||indices>65535||indices%3||!Word(r[0],0xc,verts)||verts<3||verts>65535)
            return false;
        if(!SameArray(uint32_t(ga),0,10000,meshes))return false;
        std::array<uint32_t,3> r2{};
        if(!Read(uint32_t(ma),r2.data(),sizeof(r2))||r2!=r)return false;
        out={model,id,group,meshOrdinal,r[2],r[0],surface,hash,mat,indices/3,verts};
        return true;
    }
public:
    explicit OriginalModelReader(Reader& r):read_(r){}
    // Called after the original model deserializer completes. Empty models
    // have no entries. Never retain partial or ambiguous snapshots.
    bool Capture(uint32_t model,std::vector<OriginalModelMeshOwner>& out)const {
        uint32_t id=0,table=0;Array groups{},surfaces{};
        if(!Root(model,id,table,groups,surfaces))return false;
        std::vector<OriginalModelMeshOwner> rows;
        for(uint32_t g=0;g<groups.count;++g){
            const uint64_t ga=uint64_t(groups.data)+uint64_t(g)*0x38;
            Array meshes{};
            if(ga>0xffffffffu||!ReadArray(uint32_t(ga),0,10000,meshes)||rows.size()+meshes.count>20000)return false;
            for(uint32_t i=0;i<meshes.count;++i){
                OriginalModelMeshOwner row{};
                if(!Entry(model,id,g,i,groups,surfaces,row))return false;
                rows.push_back(row);
            }
            if(!SameArray(uint32_t(ga),0,10000,meshes))return false;
        }
        if(!SameRoot(model,id,table,groups,surfaces))return false;
        out=std::move(rows);return true;
    }
    bool Verify(const OriginalModelMeshOwner& old)const {
        uint32_t id=0,table=0;Array groups{},surfaces{};
        OriginalModelMeshOwner now{};
        return Root(old.model,id,table,groups,surfaces)&&
            Entry(old.model,id,old.group,old.meshOrdinal,groups,surfaces,now)&&now==old&&
            SameRoot(old.model,id,table,groups,surfaces);
    }
private:
    bool SameRoot(uint32_t a,uint32_t id,uint32_t table,const Array& g,const Array& s)const {
        uint32_t id2=0,t2=0,v=0;
        return Word(a,0,v)&&v==0x007fd078u&&Name(a,id2)&&id2==id&&Word(a,0x2c0,t2)&&t2==table&&
            SameArray(a,0x200,10000,g)&&SameArray(table,8,1024,s);
    }
};
} // namespace hulkpc::sm3
