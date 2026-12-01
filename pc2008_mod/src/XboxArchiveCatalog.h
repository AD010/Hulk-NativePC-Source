#pragma once
// Platform-independent directory decoder shared by all PC Stuff Pack
// archive consumers. It exposes SOURCE records, never PC-translated payloads.
#include "XboxTextureCodec.h"
#include <map>
#include <unordered_map>
#include <limits>
namespace hulkpc::arc {
struct Record {uint32_t offset,size,reserved;};
using Records=std::unordered_map<uint32_t,Record>;
using Groups=std::map<std::string,Records>;
// Missing optional streaming data is not the same as a damaged archive.
enum class ArchiveState { Missing, Rejected, Available };
enum class TextureStreamMode { Standalone, ResidentOnly, Full, Reject };
constexpr TextureStreamMode SelectTextureStream(bool indexed,ArchiveState state) noexcept {
  if(!indexed)return TextureStreamMode::Standalone;
  if(state==ArchiveState::Available)return TextureStreamMode::Full;
  if(state==ArchiveState::Missing)return TextureStreamMode::ResidentOnly;
  return TextureStreamMode::Reject;
}
inline bool DecodeIndex(const Bytes& b,bool pc,Groups& out){
  if(b.size()<24||b.size()>8u*1024*1024)return false;
  const auto u=[&](size_t at){return pc?Le(b.data()+at):Be(b.data()+at);};
  const uint32_t count=u(0);
  if(count<2||count%2||count>128)return false;
  const size_t header=4+4*(count+1);
  if(header>b.size()-4||u(4)<header||u(4+4*count)!=b.size()-4||
     u(b.size()-4)!=1000)return false;
  for(unsigned i=0;i<count;++i)if(u(4+4*i)>=u(8+4*i)||u(8+4*i)>b.size()-4)return false;
  Groups groups;
  for(unsigned i=0;i<count;i+=2){
    const size_t a=u(4+4*i),p=u(8+4*i),e=u(12+4*i);
    if(p-a>256||e-p<4)return false;
    auto zero=std::find(b.begin()+a,b.begin()+p,uint8_t(0));
    if(zero==b.begin()+p||zero==b.begin()+a||zero-b.begin()-a>64)return false;
    for(auto it=b.begin()+a;it!=zero;++it)
      if(*it<33||*it>126||*it=='/'||*it=='\\')return false;
    std::string name(b.begin()+a,zero);
    auto inserted=groups.emplace(name,Records{});
    if(!inserted.second)return false;
    auto& records=inserted.first->second;
    const uint32_t n=u(p);
    if(n>100000||uint64_t(n)*16+4!=e-p)return false;
    records.reserve(n);
    uint32_t previous=0;
    for(unsigned j=0;j<n;++j){
      const size_t at=p+4+4*n+12*j;
      const uint32_t key=u(p+4+4*j);
      if(j&&key<=previous)return false;
      previous=key;
      records.emplace(key,Record{u(at),u(at+4),u(at+8)});
    }
  }
  out=std::move(groups);return true;
}
// The original archives use the uppercase first eight characters of the
// resource group, e.g. ShaderEffects -> SHADEREF, HavokMopps -> HAVOKMOP.
// A candidate is never accepted until the exact indexed ranges agree.
inline std::string ArchiveFilename(const std::string& group){
  if(group.empty())return {};
  std::string stem;
  for(char c:group){
    if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))return {};
    if(stem.size()<8)stem.push_back(Upper(c));
  }
  return stem+".ARC";
}
inline bool IndexedEnd(const Records& rows,uint64_t& end){
  if(rows.empty())return false;
  std::vector<Record> sorted;sorted.reserve(rows.size());
  for(const auto& row:rows)sorted.push_back(row.second);
  std::sort(sorted.begin(),sorted.end(),[](const Record& a,const Record& b){return a.offset<b.offset;});
  uint64_t previous=4;
  for(const auto& row:sorted){
    if(row.offset<previous||!row.size||row.reserved)return false;
    previous=uint64_t(row.offset)+row.size;
    if(previous>std::numeric_limits<uint32_t>::max())return false;
  }
  end=previous;return true;
}
}
