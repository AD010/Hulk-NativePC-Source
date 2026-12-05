#include "Sm3SharedMaterial.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <filesystem>
using namespace hulkpc::sm3;
#define CHECK(x) do {if(!(x)){std::cerr<<"failed line "<<__LINE__<<'\n';return 1;}}while(false)
int main(int argc,char** argv){
 if(argc!=3)return 2;
 std::ifstream f(argv[2],std::ios::binary);std::vector<uint8_t> corpus((std::istreambuf_iterator<char>(f)),{});
 MaterialRuns t;CHECK(t.Parse(corpus));unsigned accepted=0,rejections=0;
 for(const auto& p:SharedPasses){
  auto* pass=t.Find(p.effect,p.ordinal);CHECK(pass&&pass->slots[1]==p.slots);
  for(auto r:t.Runs(*pass))CHECK(r.group!=2);
  std::ifstream f(std::filesystem::path(argv[1])/(std::string(p.schema)+".bin"),std::ios::binary);
  std::vector<uint8_t> schema((std::istreambuf_iterator<char>(f)),{});CHECK(schema.size()==28+8*p.slots);
  std::map<uint32_t,std::vector<uint8_t>> mem;
  auto put=[&](uint32_t a,const void* b,size_t n){auto x=static_cast<const uint8_t*>(b);mem[a]={x,x+n};};
  auto u=[&](uint32_t a,uint32_t v){put(a,&v,4);};
  put(0x5a3bcf,SharedPassSelect.data(),SharedPassSelect.size());put(0x5a384b,SharedPassDeserialize.data(),SharedPassDeserialize.size());
  put(0x5c6428,SharedMaterialCall.data(),SharedMaterialCall.size());put(0x5a403a,OriginalParameterWrapper.data(),OriginalParameterWrapper.size());
  const uint32_t e=0x100000,w=0x200000,tech=0x300000,desc=0x400000,hashes=0x500000,values=0x600000,data=0x700000;
  const std::array<uint8_t,4> counts{uint8_t(p.passes),uint8_t(p.passes),uint8_t(p.passes),3};put(e+0x240,counts.data(),4);
  u(e+0x2c8,p.ordinal);u(e+0x250,tech);u(e+0x274,desc);
  std::array<uint32_t,3> wr{desc+0x24,0,data};put(w,wr.data(),12);
  const auto tr=tech+0x5c*p.ordinal;u(tr+0x4c,p.techniqueCrc);std::array<uint8_t,3> idx{uint8_t(p.ordinal),uint8_t(p.ordinal),uint8_t(p.ordinal)};put(tr+0x54,idx.data(),3);
  const auto runtime=PcDescriptorToRuntime(std::span<const uint8_t,28>(schema.data(),28));
  std::array<uint8_t,36> d{};std::memcpy(d.data(),runtime.data(),runtime.size());std::memcpy(d.data()+28,&hashes,4);std::memcpy(d.data()+32,&values,4);put(desc+0x24,d.data(),36);
  put(hashes,schema.data()+28,4*p.slots);put(values,schema.data()+28+4*p.slots,4*p.slots);
  std::array<RawMaterialSlot,4> slots{};for(unsigned i=0;i<p.slots;++i)slots[i]={i+100,2,3,4};put(data,slots.data(),16*p.slots);
  auto read=[&](uint32_t a,void* b,size_t n){auto i=mem.find(a);if(i==mem.end()||i->second.size()!=n)return false;std::memcpy(b,i->second.data(),n);return true;};
  auto verify=[&](auto b,auto digest){return digest==p.schema&&b.size()==schema.size()&&std::equal(b.begin(),b.end(),schema.begin());};
  SharedMaterialSnapshot out;CHECK(ReadSharedMaterial(read,verify,p,e,w,out));CHECK(out.count==p.slots&&out.slots==slots);++accepted;
  for(unsigned i=0;i<p.slots;++i)CHECK(out.floatValid[i]==(i<p.floats)&&out.textureValid[i]==(i>=p.floats));
  if(!std::equal(runtime.begin(),runtime.end(),schema.begin())){
   auto wrong=d;std::memcpy(wrong.data(),schema.data(),28);put(desc+0x24,wrong.data(),36);
   CHECK(!ReadSharedMaterial(read,verify,p,e,w,out));CHECK(out.slots==slots);
   put(desc+0x24,d.data(),36);++rejections;
  }
  for(auto addr:{0x5a3bcfu,e+0x2c8,e+0x240,w,tr+0x4c,tr+0x54,desc+0x24,hashes,values}){
   mem[addr][0]^=0xff;CHECK(!ReadSharedMaterial(read,verify,p,e,w,out));CHECK(out.slots==slots);mem[addr][0]^=0xff;++rejections;
  }
 }
 std::cout<<"shared material passes="<<accepted<<" rejections="<<rejections<<" group2_usage=0\n";
}
