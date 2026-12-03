#include "Sm3OriginalTexture.h"
#include <iostream>
using namespace hulkpc::sm3;
#define CHECK(x) do {if(!(x)){std::cerr<<"failed line "<<__LINE__<<'\n';return 1;}}while(false)
int main(){
 std::map<uint32_t,std::vector<uint8_t>> mem;
 auto put=[&](uint32_t a,const auto& b){mem[a]={b.begin(),b.end()};};
 auto word=[&](uint32_t a,uint32_t v){put(a,std::array<uint8_t,4>{uint8_t(v),uint8_t(v>>8),uint8_t(v>>16),uint8_t(v>>24)});};
 put(0x5a3d83,OriginalTextureSlotPS);put(0x5a3ee0,OriginalTextureSlotVS);
 put(0x5debe6,OriginalTextureBindPS);put(0x5dece1,OriginalTextureBindVS);
 word(0x1001f4,0x200000);word(0x200018,0x300000);word(0x400018,0x500000);
 auto read=[&](uint32_t a,void* b,size_t n){auto i=mem.find(a);if(i==mem.end()||i->second.size()!=n)return false;std::memcpy(b,i->second.data(),n);return true;};
 OriginalTextureWitness w;
 for(unsigned stage:{1u,2u}){
  CHECK(ReadOriginalTexture(read,stage,RawMaterialSlot{0x100000,0x400000,0x80000002,0},w));
  CHECK(w.native==0x300000&&w.descriptor==0x200000&&w.resourcePath&&w.samplerOverride==0x80000002);
  CHECK(ReadOriginalTexture(read,stage,RawMaterialSlot{0,0x400000,7,0},w));
  CHECK(w.native==0x500000&&w.descriptor==0x400000&&!w.resourcePath&&w.samplerOverride==7);
  auto original=w;
  for(auto bad:{RawMaterialSlot{0,0,0,0},RawMaterialSlot{0xffffffff,0x400000,0,0},RawMaterialSlot{0,0xfffffff0,0,0},RawMaterialSlot{0x999000,0x400000,0,0}}){
   CHECK(!ReadOriginalTexture(read,stage,bad,w));CHECK(w.native==original.native&&w.descriptor==original.descriptor);
  }
 }
 for(auto a:{0x5a3d83u,0x5debe6u,0x5a3ee0u,0x5dece1u}){
  mem[a][0]^=1;CHECK(!ReadOriginalTexture(read,a==0x5a3d83||a==0x5debe6?2:1,RawMaterialSlot{0,0x400000,0,0},w));mem[a][0]^=1;
 }
 unsigned count=0;
 auto unstable=[&](uint32_t a,void* b,size_t n){bool ok=read(a,b,n);if(ok&&a==0x200018&&++count==2){uint32_t v=0x600000;std::memcpy(b,&v,4);}return ok;};
 CHECK(!ReadOriginalTexture(unstable,2,RawMaterialSlot{0x100000,0,0,0},w));
 std::cout<<"original texture descriptor: both stages, both paths, 13 rejection cases passed\n";
}
