#include "XboxArchiveCatalog.h"
#include <cassert>
using namespace hulkpc::arc;
static Bytes Make(bool pc){
  const std::vector<std::string> names={"Objects","Havoks","WaveBanks","Textures","TexStreams","ShaderEffects","HavokMopps"};
  const unsigned count=unsigned(names.size()*2);
  Bytes b(4+4*(count+1));
  auto write=[&](size_t at,uint32_t n){
    for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(n>>(8*(pc?i:3-i)));
  };
  auto add=[&](uint32_t n){auto at=b.size();b.resize(at+4);write(at,n);};
  write(0,count);
  for(unsigned i=0;i<names.size();++i){
    write(4+8*i,uint32_t(b.size()));b.insert(b.end(),names[i].begin(),names[i].end());b.push_back(0);
    write(8+8*i,uint32_t(b.size()));add(2);add(1);add(2);add(4);add(8);add(0);add(12);add(16);add(0);
  }
  write(4+4*count,uint32_t(b.size()));add(1000);return b;
}
int main(){
  for(bool pc:{true,false}){
    auto b=Make(pc);Groups groups;
    assert(DecodeIndex(b,pc,groups));assert(groups.size()==7);
    for(const auto& n:{"Objects","Havoks","WaveBanks","Textures","TexStreams","ShaderEffects","HavokMopps"}){
      assert(groups.count(n)==1);uint64_t end=0;
      assert(IndexedEnd(groups.at(n),end)&&end==28);
    }
    assert(!DecodeIndex(b,!pc,groups));b.pop_back();assert(!DecodeIndex(b,pc,groups));
  }
  assert(ArchiveFilename("ShaderEffects")=="SHADEREF.ARC");
  assert(ArchiveFilename("HavokMopps")=="HAVOKMOP.ARC");
  assert(ArchiveFilename("Objects")=="OBJECTS.ARC");
  assert(ArchiveFilename("WaveBanks")=="WAVEBANK.ARC");
  assert(ArchiveFilename("../Objects").empty());
  for(auto state:{ArchiveState::Missing,ArchiveState::Rejected,ArchiveState::Available})
    assert(SelectTextureStream(false,state)==TextureStreamMode::Standalone);
  assert(SelectTextureStream(true,ArchiveState::Missing)==TextureStreamMode::ResidentOnly);
  assert(SelectTextureStream(true,ArchiveState::Rejected)==TextureStreamMode::Reject);
  assert(SelectTextureStream(true,ArchiveState::Available)==TextureStreamMode::Full);
  uint64_t end=0;
  assert(!IndexedEnd(Records{{1,{4,8,0}},{2,{8,8,0}}},end));
  assert(!IndexedEnd(Records{{1,{4,8,1}}},end));
}
