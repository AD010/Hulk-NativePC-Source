#pragma once
#include "XboxTextureCodec.h"
#include "../bridge/tools/DdsCacheFormat.h"
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <cwchar>
#include <utility>
#include <list>
namespace hulkpc::arc {
namespace fs=std::filesystem;
struct Record {uint32_t offset,size;};
using Records=std::unordered_map<uint32_t,Record>;
using DigestFn=bool(*)(const void*,UINT,wchar_t(&)[65]);
inline bool ReadFilePart(const fs::path& path,uint64_t off,size_t len,Bytes& out){
  if(!len||len>Limit)return false;
  std::ifstream f(path,std::ios::binary|std::ios::ate);
  if(!f)return false;auto n=f.tellg();
  if(n<0||off>uint64_t(n)||len>uint64_t(n)-off)return false;
  Bytes data(len);f.seekg(static_cast<std::streamoff>(off));
  if(!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(len)))return false;
  out=std::move(data);return true;
}
inline bool ReadIndex(const fs::path& path,bool pc,DigestFn digest,Records& textures,Records& streams){
  std::error_code ec;auto n=fs::file_size(path,ec);Bytes b;
  if(ec||n<16||n>1048576||!ReadFilePart(path,0,size_t(n),b))return false;
  wchar_t hash[65]{};if(!digest(b.data(),UINT(b.size()),hash))return false;
  if(pc?std::wcscmp(hash,L"3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a")!=0:
     (std::wcscmp(hash,L"ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d")&&
      std::wcscmp(hash,L"46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820")))return false;
  auto u=[&](size_t at){return pc?Le(b.data()+at):Be(b.data()+at);};
  uint32_t count=u(0);
  if(!count||count%2||count>128||4+4*(count+1)>b.size())return false;
  for(unsigned i=0;i<count;i+=2){
    size_t a=u(4+4*i),p=u(8+4*i),e=u(12+4*i);
    if(a>=p||p>=e||e>b.size()||e-p<4)return false;
    auto zero=std::find(b.begin()+a,b.begin()+p,uint8_t(0));
    if(zero==b.begin()+p)return false;
    std::string name(b.begin()+a,zero);
    Records* dst=name=="Textures"?&textures:name=="TexStreams"?&streams:nullptr;
    if(!dst)continue;
    uint32_t c=u(p);if(uint64_t(c)*16+4!=e-p)return false;
    for(unsigned j=0;j<c;++j){
      size_t at=p+4+4*c+12*j;uint32_t k=u(p+4+4*j),off=u(at),len=u(at+4);
      if(off<4||!len||u(at+8)||!dst->emplace(k,Record{off,len}).second)return false;
    }
  }
  return !textures.empty();
}
inline bool ArchiveMatches(const fs::path& path,const Records& records){
  uint64_t end=4;for(const auto& item:records)end=std::max(end,uint64_t(item.second.offset)+item.second.size);
  Bytes prefix;std::error_code ec;auto len=fs::file_size(path,ec);
  return !ec&&end<=len&&ReadFilePart(path,0,4,prefix)&&Le(prefix.data())==end;
}
inline bool ReadRecord(const fs::path& path,const Records& records,uint32_t key,Bytes& data){
  auto it=records.find(key);return it!=records.end()&&ReadFilePart(path,it->second.offset,it->second.size,data);
}
class Source {
  fs::path pcArc,xbArc,streamsArc;
  Records pc,xb,streams;
  struct Owner{uint32_t key;std::string name;};
  std::unordered_map<std::wstring,Owner> owners;
  struct Cached {std::wstring key;Bytes bytes;};
  std::list<Cached> cache;
  size_t cacheBytes=0;
  static constexpr size_t CacheBudget=32u<<20;
  std::unordered_set<std::wstring> conflicts,failed;
  bool ready=false,hasStreams=false;
  std::mutex mutex;
public:
  bool Init(const fs::path& game,DigestFn digest){
    const auto data=game/L"data",source=game/L"HulkBridge"/L"Xbox360";
    Records ignored;
    if(!ReadIndex(data/L"index.ind",true,digest,pc,ignored)){
      pc.clear();ignored.clear();
      if(!ReadIndex(game/L"index.ind",true,digest,pc,ignored))return false;
    }
    pcArc=data/L"TEXTURES.ARC";
    if(!ArchiveMatches(pcArc,pc)){pcArc=game/L"TEXTURES.ARC";if(!ArchiveMatches(pcArc,pc))return false;}
    xbArc=source/L"TEXTURES.ARC";
    if(!ReadIndex(source/L"INDEX.IND",false,digest,xb,streams)||!ArchiveMatches(xbArc,xb))return false;
    streamsArc=source/L"TEXSTREA.ARC";hasStreams=ArchiveMatches(streamsArc,streams);
    // Scan one record at a time to map the actual original PC DDS digest.
    // No wholesale ARC read or memory mapping; unrelated identical DDS
    // payloads are excluded even when one is not present on Xbox.
    for(const auto& item:pc){
      Bytes raw;std::string name;size_t base;
      if(!ReadRecord(pcArc,pc,item.first,raw)||!Name(raw,"TXFL",item.first,name,base))continue;
      const size_t limit=std::min(raw.size(),size_t(512));
      if(base>=limit)continue;
      const uint8_t magic[]={'D','D','S',' '};
      auto at=std::search(raw.begin()+base,raw.begin()+limit,magic,magic+4);
      if(at==raw.begin()+limit)continue;
      const size_t pos=at-raw.begin(),len=raw.size()-pos;
      dds::Info info;
      if(!dds::Parse(raw.data()+pos,len,info))continue;
      wchar_t hash[65]{};if(!digest(raw.data()+pos,UINT(len),hash))continue;
      for(auto& c:name)c=Upper(c);
      if(!owners.emplace(hash,Owner{item.first,std::move(name)}).second)conflicts.emplace(hash);
    }
    ready=!owners.empty();return ready;
  }
  bool Active()const{return ready;}
  bool Convert(const wchar_t* hash,const dds::Info& original,bool same,Bytes& result){
    std::lock_guard<std::mutex> lock(mutex);
    if(!ready||conflicts.count(hash)||failed.count(hash))return false;
    auto owner=owners.find(hash);if(owner==owners.end())return false;
    for(auto it=cache.begin();it!=cache.end();++it)if(it->key==hash){
      result=it->bytes;cache.splice(cache.begin(),cache,it);return true;
    }
    uint32_t key=owner->second.key;Bytes raw,st;
    std::string name;size_t base;
    if(!ReadRecord(xbArc,xb,key,raw)||!Name(raw,"LFXT",key,name,base)||PlatformUi(name)){failed.emplace(hash);return false;}
    for(auto& c:name)c=Upper(c);
    if(name!=owner->second.name){failed.emplace(hash);return false;}
    uint32_t sk=Hash(name+"_STREAM");const Bytes* stream=nullptr;
    if(streams.count(sk)){
      if(!hasStreams||!ReadRecord(streamsArc,streams,sk,st)){failed.emplace(hash);return false;}
      stream=&st;
    }
    dds::Info shape;
    if(!Decode(raw,key,stream,result)||!dds::Parse(result.data(),result.size(),shape)||
       !dds::Upgrade(original,shape,same)){failed.emplace(hash);return false;}
    if(result.size()<=CacheBudget){
      while(!cache.empty()&&cacheBytes+result.size()>CacheBudget){
        cacheBytes-=cache.back().bytes.size();cache.pop_back();
      }
      cache.push_front({hash,result});cacheBytes+=result.size();
    }
    return true;
  }
};
}
