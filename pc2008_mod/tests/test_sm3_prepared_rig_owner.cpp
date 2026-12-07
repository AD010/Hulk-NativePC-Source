#include "Sm3PreparedRigOwner.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <openssl/sha.h>
using namespace hulkpc::sm3;
using Bytes=std::vector<uint8_t>;
static Bytes read(const char* p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
static bool hash(std::span<const uint8_t> b,std::array<uint8_t,32>& out){return SHA256(b.data(),b.size(),out.data())!=nullptr;}
struct GeoRow {uint32_t model,group,mesh,surface,classId,vertices,indices,paletteCount;std::array<uint8_t,32> source;std::array<uint16_t,32> palette;};
struct Geometry {std::map<std::tuple<uint32_t,uint32_t,uint32_t>,GeoRow> rows;const GeoRow* Find(uint32_t m,uint32_t g,uint32_t i)const{auto p=rows.find({m,g,i});return p==rows.end()?nullptr:&p->second;}};
struct MatRow{uint32_t classId,effect,key;};
struct Materials {std::map<std::pair<uint32_t,uint32_t>,MatRow> rows;const MatRow* Find(uint32_t m,uint32_t s)const{auto p=rows.find({m,s});return p==rows.end()?nullptr:&p->second;}};
struct Stage{uint32_t model,geometryCount;std::array<uint8_t,32> sourceModel;};
int main(int argc,char** argv){
    if(argc==1){PreparedRigOwnerCatalog empty; assert(empty.Models().empty());return 0;}
    assert(argc==5);auto bank=read(argv[1]),geo=read(argv[2]),mat=read(argv[3]),native=read(argv[4]);
    Geometry geometry;Materials materials;assert(geo.size()==9*184&&mat.size()==3*40);
    for(size_t at=0;at<geo.size();at+=184){auto p=geo.data()+at;GeoRow r{RigOwnerWord(p),RigOwnerWord(p+4),RigOwnerWord(p+8),RigOwnerWord(p+12),RigOwnerWord(p+16),RigOwnerWord(p+24),RigOwnerWord(p+28),RigOwnerWord(p+44),{}, {}};std::copy_n(p+56,32,r.source.begin());for(size_t j=0;j<32;++j)r.palette[j]=uint16_t(p[120+2*j]|(uint16_t(p[121+2*j])<<8));assert(geometry.rows.emplace(std::tuple{r.model,r.group,r.mesh},r).second);}
    for(size_t at=0;at<mat.size();at+=40){auto p=mat.data()+at;assert(materials.rows.emplace(std::pair{RigOwnerWord(p),RigOwnerWord(p+4)},MatRow{RigOwnerWord(p+8),RigOwnerWord(p+12),RigOwnerWord(p+16)}).second);}
    std::map<uint32_t,std::span<const uint8_t>> models;assert(native.size()>=12&&!std::memcmp(native.data(),"RIGFIX01",8)&&RigOwnerWord(native.data()+8)==2);
    for(size_t at=12;at<native.size();){assert(native.size()-at>=8);uint32_t id=RigOwnerWord(native.data()+at),n=RigOwnerWord(native.data()+at+4);at+=8;assert(n&&n<=native.size()-at&&models.emplace(id,std::span<const uint8_t>(native).subspan(at,n)).second);at+=n;}
    auto provider=[&](uint32_t id){auto p=models.find(id);return p==models.end()?std::span<const uint8_t>{}:p->second;};
    PreparedRigOwnerCatalog rig;assert(rig.Load(bank,geometry,materials,hash)&&rig.Models().size()==2&&rig.Meshes().size()==9);size_t negatives=0;
    for(size_t i=0;i<bank.size();++i){bank[i]^=1;assert(!rig.Load(bank,geometry,materials,hash));bank[i]^=1;assert(rig.Models().size()==2&&rig.Meshes().size()==9);++negatives;}
    for(const auto& m:rig.Models()){
        Stage s{m.source,m.count,m.sourceDigest};std::vector<GeoRow> rows;for(auto& [key,row]:geometry.rows)if(row.model==m.source)rows.push_back(row);
        auto span=std::span<const GeoRow>(rows);uint32_t out=0;assert(rig.Verify(s,span,provider,hash,out)&&out==m.native);
        auto reject=[&](auto&& get){out=0x1234;assert(!rig.Verify(s,span,get,hash,out)&&out==0x1234);++negatives;};
        for(auto& r:rows){auto old=r; r.palette[0]^=1;reject(provider);r=old;r.vertices++;reject(provider);r=old;r.surface++;reject(provider);r=old;r.classId^=1;reject(provider);r=old;r.indices+=3;reject(provider);r=old;r.source[0]^=1;reject(provider);r=old;}
        for(auto& r:rows){auto key=std::tuple{r.model,r.group,r.mesh};auto& orig=geometry.rows.at(key);orig.palette[0]^=1;assert(!rig.Load(bank,geometry,materials,hash));orig.palette[0]^=1;++negatives;}
        s.sourceModel[0]^=1;reject(provider);s.sourceModel[0]^=1;
        auto no=[](uint32_t){return std::span<const uint8_t>{};};reject(no);
        Bytes mutated(provider(m.native).begin(),provider(m.native).end());auto wrong=[&](uint32_t){return std::span<const uint8_t>(mutated);};
        for(size_t i:{size_t(0),mutated.size()/2,mutated.size()-1}){mutated[i]^=1;reject(wrong);mutated[i]^=1;}
        out=0x1234;assert(!rig.Verify(s,span.first(span.size()-1),provider,hash,out)&&out==0x1234);++negatives;
    }
    std::cout<<"actual rig models=2 meshes=9 negative cases="<<negatives<<'\n';
}
