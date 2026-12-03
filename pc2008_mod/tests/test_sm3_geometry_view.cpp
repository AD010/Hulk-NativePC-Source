#include "Sm3GeometryView.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
using namespace hulkpc::sm3;
#define CHECK(x) do{if(!(x)){std::cerr<<"line "<<__LINE__<<" failed\n";return 1;}}while(false)
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream file(argv[1],std::ios::binary);
    std::vector<uint8_t> raw((std::istreambuf_iterator<char>(file)),{});
    size_t at=0;uint64_t meshes=0,verts=0,indices=0;unsigned corruptions=0;
    while(at<raw.size()){
        CHECK(raw.size()-at>=64);
        const auto* p=raw.data()+at;
        const uint64_t n=64ull+4ull*GeoU32(p+60)+uint64_t(GeoU32(p+48))*GeoU32(p+56)+2ull*GeoU32(p+52);
        CHECK(n<=raw.size()-at);
        const auto bytes=std::span<const uint8_t>(p,size_t(n));
        GeometryView v;CHECK(ParseGeometry(bytes,v));
        if(meshes==0){
            std::vector<uint8_t> b(bytes.begin(),bytes.end());
            const auto reject=[&](size_t i,uint8_t x){
                const auto old=b[i];b[i]=x;auto prior=v;
                const bool bad=!ParseGeometry(b,v);b[i]=old;
                return bad&&v.model==prior.model&&v.vertices.data()==prior.vertices.data();
            };
            CHECK(reject(0,0));CHECK(reject(60,0));CHECK(reject(56,0));CHECK(reject(64,0));
            const size_t start=64+4*v.attributeCount;
            CHECK(reject(start+v.stride-1,0xff));
            CHECK(reject(start+v.vertices.size()+1,0xff));
            CHECK(!ParseGeometry(bytes.first(bytes.size()-1),v));corruptions=7;
        }
        ++meshes;verts+=v.vertexCount;indices+=v.indexCount;at+=size_t(n);
    }
    CHECK(meshes==17140&&verts==2522989&&indices==5815287&&corruptions==7);
    std::cout<<"geometry meshes="<<meshes<<" vertices="<<verts<<" indices="<<indices<<" malformed_rejected="<<corruptions<<"\n";
}
