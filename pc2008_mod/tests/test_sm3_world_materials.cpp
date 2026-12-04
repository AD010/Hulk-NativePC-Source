#include "Sm3MaterialTextures.h"
#include "Sm3WorldMaterialWire.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>
#include <iostream>

struct Run {uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
struct Pass {std::array<uint32_t,3> slots;std::vector<Run> runs;};
struct Table {
 std::map<std::pair<uint32_t,uint32_t>,Pass> passes;
 const Pass* Find(uint32_t e,uint32_t o)const{
  auto i=passes.find({e,o});return i==passes.end()?nullptr:&i->second;
 }
 const auto& Runs(const Pass& p)const{return p.runs;}
};
struct Texture {uintptr_t texture{};std::array<uint32_t,13> sampler{};bool valid{};};
struct Inputs {std::array<Texture,4> vertexTextures{};std::array<Texture,16> pixelTextures{};};
static std::vector<uint8_t> bytes(const char* path){
 std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};
}
static uint32_t le(const std::vector<uint8_t>& b,size_t p){
 assert(p+4<=b.size());return uint32_t(b[p])|uint32_t(b[p+1])<<8|uint32_t(b[p+2])<<16|uint32_t(b[p+3])<<24;
}
int main(int argc,char** argv){
 using namespace hulkpc::sm3;
 // Ordinary source-only regression: exact Metal wire with four resource IDs.
 std::array<uint8_t,52> wire{};
 auto set=[&](unsigned i,uint32_t x){for(unsigned j=0;j<4;++j)wire[i*4+j]=uint8_t(x>>(24-8*j));};
 set(0,0x4d82b383);set(1,5);set(2,7);set(3,4);
 for(unsigned i=0;i<4;++i)set(4+i,i+1);
 for(unsigned i=0;i<5;++i)set(8+i,0x3f800000);
 auto crc=WorldMaterialCrc(wire);WorldMaterialWire v;
 assert(DecodeWorldMaterial(wire,crc,v)&&v.firstTextureSlot==6&&v.textures[3]==4);
 wire[12]^=1;assert(!DecodeWorldMaterial(wire,crc,v));wire[12]^=1;
 std::array<WorldTextureWitness<Texture>,4> world{};
 for(unsigned i=0;i<4;++i)world[i]={i+1,{i+1,{},true}};
 std::array<Texture,10> worldSlots{};
 assert(BuildWorldTextureSlots(v,world,worldSlots)&&worldSlots[6].texture==1&&worldSlots[9].texture==4);
 world[2].id=99;assert(!BuildWorldTextureSlots(v,world,worldSlots)&&worldSlots[8].texture==3);
 Table t;
 t.passes[{1,0}]={{1,10,1},{{2,3,1,6,1,1,0},{2,3,1,9,4,1,0},{1,3,0,0,0,1,0}}};
 std::array<Texture,1> global{{{100,{},true}}};
 std::array<Texture,10> material{};
 material[6]={1,{},true};material[9]={4,{},true};
 std::array<MaterialTextureBlock<Texture>,3> blocks{{{global},{material},{}}};
 Inputs in;
 assert(ApplyMaterialTextures(t,1,0,blocks,in));
 assert(in.pixelTextures[1].texture==1&&in.pixelTextures[4].texture==4&&in.vertexTextures[0].texture==100);
 material[9].valid=false;Inputs invalid;
 assert(!ApplyMaterialTextures(t,1,0,blocks,invalid)&&!invalid.pixelTextures[1].valid);
 material[9].valid=true;invalid.pixelTextures[4]={99,{},true};
 assert(!ApplyMaterialTextures(t,1,0,blocks,invalid)&&!invalid.pixelTextures[1].valid&&invalid.pixelTextures[4].texture==99);
 material[9].sampler[0]=7;assert(!ApplyMaterialTextures(t,1,0,blocks,in));
 // Optional private corpus validation. This tests source-index mapping,
 // not actual D3D9 COM objects or game rendering.
 if(argc==1)return 0;
 assert(argc==3);
 auto m=bytes(argv[1]),b=bytes(argv[2]);
 assert(le(m,12)==2597&&le(m,16)==27132&&m.size()==832432);
 Table full;unsigned passCount=0,textureRuns=0;
 for(unsigned i=0;i<2597;++i){
  size_t p=20+28*i;auto e=le(m,p),o=le(m,p+4);
  if(e!=0x37363679&&e!=0xdfd34f61)continue;
  Pass pass{{le(m,p+8),le(m,p+12),le(m,p+16)},{}};
  for(unsigned j=0;j<le(m,p+24);++j){
   size_t q=20+2597*28+28*(le(m,p+20)+j);
   pass.runs.push_back({le(m,q),le(m,q+4),le(m,q+8),le(m,q+12),le(m,q+16),le(m,q+20),le(m,q+24)});
  }
  assert(full.passes.emplace(std::make_pair(e,o),pass).second);
  std::array<std::vector<Texture>,3> slots;
  for(unsigned g=0;g<3;++g){slots[g].resize(pass.slots[g]);for(unsigned j=0;j<slots[g].size();++j)
   slots[g][j]={1+uintptr_t(g*1000+j),{},true};}
  std::array<MaterialTextureBlock<Texture>,3> src{{{slots[0]},{slots[1]},{slots[2]}}};
  Inputs i0;assert(ApplyMaterialTextures(full,e,o,src,i0));
  for(const auto& r:pass.runs)if(r.registerSet==3){
   for(unsigned j=0;j<r.count;++j)assert((r.stage==1?i0.vertexTextures[r.reg+j]:i0.pixelTextures[r.reg+j]).texture==1+uintptr_t(r.group*1000+r.slot+j));
   if(r.group==1)textureRuns+=r.count;
  }
  ++passCount;
 }
 assert(passCount==41&&textureRuns==48);
 assert(le(b,8)==1&&le(b,12)==3662);
 size_t p=16;unsigned count=0,metal=0,plastic=0;
 std::pair<uint32_t,uint32_t> last{};
 while(p<b.size()){
  const auto model=le(b,p),ordinal=le(b,p+4),key=le(b,p+8),n=le(b,p+12);p+=16;
  assert(p+n<=b.size()&&(std::make_pair(model,ordinal)>last));
  WorldMaterialWire row;
  assert(DecodeWorldMaterial(std::span<const uint8_t>(b).subspan(p,n),key,row));p+=n;
  for(unsigned i=0;i<4;++i)world[i]={row.textures[i],{row.textures[i],{},true}};
  assert(BuildWorldTextureSlots(row,world,worldSlots));
  for(unsigned i=0;i<4;++i)assert(worldSlots[row.firstTextureSlot+i].texture==row.textures[i]);
  last={model,ordinal};++count;
  if(row.classId==0x4d82b383)++metal;else ++plastic;
 }
 assert(count==3662&&metal==2817&&plastic==845&&p==b.size());
 std::cout<<count<<" original material wires, "<<passCount<<" original pass routes, "<<textureRuns<<" material sampler runs passed\n";
}
