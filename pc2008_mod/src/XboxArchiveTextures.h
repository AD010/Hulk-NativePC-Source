#pragma once
#include "XboxArchiveCatalog.h"
#include "../bridge/tools/DdsCacheFormat.h"
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <cwchar>
#include <utility>
#include <list>
#include <windows.h>
namespace hulkpc::arc {
namespace fs=std::filesystem;
using DigestFn=bool(*)(const void*,UINT,wchar_t(&)[65]);
// A sequential catalog scan keeps one read-only ARC handle open. Every
// indexed extent still receives the same bounds check as an individual read.
inline bool ReadFilePart(std::ifstream& f,uint64_t size,uint64_t off,size_t len,Bytes& out){
  if(!len||len>Limit||off>size||len>size-off)return false;
  Bytes data(len);
  f.seekg(static_cast<std::streamoff>(off));
  if(!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(len)))return false;
  out=std::move(data);return true;
}
inline bool ReadFilePart(const fs::path& path,uint64_t off,size_t len,Bytes& out){
  if(!len||len>Limit)return false;
  std::ifstream f(path,std::ios::binary|std::ios::ate);
  if(!f)return false;auto n=f.tellg();
  return n>=0 && ReadFilePart(f,uint64_t(n),off,len,out);
}
inline bool ReadIndex(const fs::path& path,bool pc,DigestFn digest,Groups& groups){
  std::error_code ec;auto n=fs::file_size(path,ec);Bytes b;
  if(ec||n<24||n>1048576||!ReadFilePart(path,0,size_t(n),b))return false;
  wchar_t hash[65]{};if(!digest(b.data(),UINT(b.size()),hash))return false;
  if(pc?std::wcscmp(hash,L"3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a")!=0:
     (std::wcscmp(hash,L"ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d")&&
      std::wcscmp(hash,L"46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820")))return false;
  return DecodeIndex(b,pc,groups);
}
inline bool ArchiveMatches(const fs::path& path,const Records& records){
  uint64_t end=0;if(!IndexedEnd(records,end))return false;
  Bytes prefix;std::error_code ec;auto len=fs::file_size(path,ec);
  return !ec&&end<=len&&ReadFilePart(path,0,4,prefix)&&Le(prefix.data())==end;
}
// Unified source router: a consumer may ask for any category/hash, but
// no raw Xbox record is returned to a PC engine API without its codec.
class Catalog {
  Groups groups;
  std::map<std::string,fs::path> archives;
  std::unordered_set<std::string> rejected;
public:
  bool Open(const fs::path& index,const fs::path& directory,bool pc,DigestFn digest){
    Groups parsed;
    if(!ReadIndex(index,pc,digest,parsed))return false;
    // Reject ambiguous truncated category names, even with identical extents.
    std::map<std::string,unsigned> names;
    for(const auto& g:parsed){auto file=ArchiveFilename(g.first);if(!file.empty())++names[file];}
    std::map<std::string,fs::path> available;
    std::unordered_set<std::string> invalid;
    for(const auto& g:parsed){
      auto file=ArchiveFilename(g.first);
      if(file.empty()||names[file]!=1){invalid.emplace(g.first);continue;}
      auto mount=[&](const fs::path& path){
        if(ArchiveMatches(path,g.second)){
          available.emplace(g.first,path);invalid.erase(g.first);return true;
        }
        // Missing files are optional; directories, unreadable files and
        // invalid extents are not. Permit a valid alternate filename.
        std::error_code ec;
        const bool exists=fs::exists(path,ec);
        if(exists||ec)invalid.emplace(g.first);
        return false;
      };
      if(!mount(directory/fs::path(file)) && g.first=="TexStreams"){
        for(const auto* alt:{L"TEXSTREAMS.ARC",L"TEXSTREAM.ARC"}){
          if(mount(directory/alt))break;
        }
      }
    }
    groups=std::move(parsed);archives=std::move(available);rejected=std::move(invalid);return true;
  }
  const Groups& Index()const{return groups;}
  const Records* Find(const std::string& category)const{
    auto it=groups.find(category);return it==groups.end()?nullptr:&it->second;
  }
  ArchiveState State(const std::string& category)const{
    if(archives.count(category))return ArchiveState::Available;
    return rejected.count(category)?ArchiveState::Rejected:ArchiveState::Missing;
  }
  bool Available(const std::string& category)const{return State(category)==ArchiveState::Available;}
  size_t Mounted()const{return archives.size();}
  template<class Visit> bool Scan(const std::string& category,Visit visit)const{
    auto rows=Find(category);auto source=archives.find(category);
    if(!rows||source==archives.end())return false;
    std::ifstream f(source->second,std::ios::binary|std::ios::ate);
    if(!f)return false;
    const auto n=f.tellg();if(n<0)return false;
    // Index order is resource hash order. Read records in physical order
    // instead to avoid thousands of backward seeks on slow storage.
    std::vector<const Records::value_type*> ordered;
    ordered.reserve(rows->size());
    for(const auto& item:*rows)ordered.push_back(&item);
    std::sort(ordered.begin(),ordered.end(),[](auto a,auto b){
      return a->second.offset<b->second.offset;
    });
    for(const auto* item:ordered){
      const auto& r=item->second;
      if(!r.size||r.offset>uint64_t(n)||r.size>uint64_t(n)-r.offset)return false;
      // These records cannot contain a DDS accepted by our bounded parser.
      // Do not allocate an oversized archive record inside this x86 process.
      // Refuse a partial owner index rather than guessing its ownership.
      if(r.size>Limit)return false;
      Bytes raw;
      if(!ReadFilePart(f,uint64_t(n),r.offset,r.size,raw)||
         !visit(item->first,raw))return false;
    }
    return true;
  }
  bool Read(const std::string& category,uint32_t key,Bytes& out)const{
    auto rows=Find(category);auto source=archives.find(category);
    if(!rows||source==archives.end())return false;
    auto r=rows->find(key);
    return r!=rows->end()&&ReadFilePart(source->second,r->second.offset,r->second.size,out);
  }
};
class Source {
  fs::path diskRoot;
  Catalog pcCatalog,xboxCatalog;
  DigestFn digestFn=nullptr;
  bool diskCache=false;
  struct Owner{uint32_t key;std::string name;};
  std::unordered_map<std::wstring,Owner> owners;
  struct Cached {std::wstring key;Bytes bytes;};
  std::list<Cached> cache;
  size_t cacheBytes=0;
  static constexpr size_t CacheBudget=32u<<20;
  std::unordered_set<std::wstring> conflicts,failed;
  bool ready=false;
  ArchiveState streamState=ArchiveState::Missing;
  std::mutex mutex;
  // A cache entry is tied to the exact PC DDS, Xbox resident bytes,
  // original stream bytes and codec version. Never trust an old file merely
  // because a resource ID or timestamp matches.
  std::wstring DiskKey(const wchar_t* pcHash,const Bytes& raw,const Bytes* stream,bool residentOnly){
    wchar_t a[65]{},b[65]{};
    if(!digestFn||!digestFn(raw.data(),UINT(raw.size()),a))return {};
    if(stream&&!digestFn(stream->data(),UINT(stream->size()),b))return {};
    std::wstring key=std::wstring(L"v2-")+pcHash+L"-"+a+L"-"+(stream?b:(residentOnly?L"resident":L"standalone"));
    wchar_t result[65]{};
    if(!digestFn(key.data(),UINT(key.size()*sizeof(wchar_t)),result))return {};
    return result;
  }
  bool ReadDisk(const std::wstring& key,const dds::Info& original,bool same,Bytes& result){
    if(key.empty())return false;
    const auto path=diskRoot/(key+L".hbc");
    std::error_code ec;auto n=fs::file_size(path,ec);
    if(ec||n<128+64||n>Limit+64)return false;
    std::ifstream f(path,std::ios::binary);
    if(!f)return false;
    char expected[64]{};
    Bytes bytes(size_t(n)-64);
    if(!f.read(expected,64)||!f.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))return false;
    wchar_t actual[65]{};
    if(!digestFn(bytes.data(),UINT(bytes.size()),actual))return false;
    for(unsigned i=0;i<64;++i)if(actual[i]!=wchar_t(expected[i]))return false;
    dds::Info shape;
    if(!dds::Parse(bytes.data(),bytes.size(),shape)||!dds::Upgrade(original,shape,same))return false;
    result=std::move(bytes);return true;
  }
  void WriteDisk(const std::wstring& key,const Bytes& result){
    if(key.empty()||result.size()>Limit)return;
    wchar_t sha[65]{};
    if(!digestFn(result.data(),UINT(result.size()),sha))return;
    std::error_code ec;fs::create_directories(diskRoot,ec);if(ec)return;
    const auto dest=diskRoot/(key+L".hbc");
    // Unique temporary sibling and atomic rename; no partial file is exposed.
    wchar_t temp[MAX_PATH]{};
    if(!GetTempFileNameW(diskRoot.c_str(),L"hbc",0,temp))return;
    struct Temp {const wchar_t* p;~Temp(){DeleteFileW(p);}} cleanup{temp};
    std::ofstream f(fs::path(temp),std::ios::binary|std::ios::trunc);
    if(!f)return;
    char ascii[64];for(unsigned i=0;i<64;++i)ascii[i]=char(sha[i]);
    f.write(ascii,64);
    f.write(reinterpret_cast<const char*>(result.data()),static_cast<std::streamsize>(result.size()));
    f.close();if(!f)return;
    MoveFileExW(temp,dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
  }
public:
  bool Init(const fs::path& game,DigestFn digest,bool persist=true){
    std::lock_guard<std::mutex> lock(mutex);
    ready=false;
    owners.clear();conflicts.clear();failed.clear();cache.clear();cacheBytes=0;
    digestFn=digest;
    if(!digestFn)return false;
    diskCache=persist;
    // Codec v2 adds BC2 and a separately identified resident-only path.
    diskRoot=game/L"HulkBridge"/L"cache"/L"textures-v2";
    const auto data=game/L"data",source=game/L"HulkBridge"/L"Xbox360";
    if(!pcCatalog.Open(data/L"index.ind",data,true,digest)||!pcCatalog.Available("Textures")){
      if(!pcCatalog.Open(game/L"index.ind",data,true,digest)||!pcCatalog.Available("Textures"))
        if(!pcCatalog.Open(game/L"index.ind",game,true,digest)||!pcCatalog.Available("Textures"))return false;
    }
    // Use a single original source family, including the optional Data layout.
    if(!xboxCatalog.Open(source/L"INDEX.IND",source,false,digest)||!xboxCatalog.Available("Textures")){
      const auto nested=source/L"Data";
      if(!xboxCatalog.Open(nested/L"INDEX.IND",nested,false,digest)||!xboxCatalog.Available("Textures"))return false;
    }
    streamState=xboxCatalog.State("TexStreams");
    const auto* pc=pcCatalog.Find("Textures");
    if(!pc)return false;
    // Scan one record at a time to map the actual original PC DDS digest.
    // No wholesale ARC read or memory mapping; unrelated identical DDS
    // payloads are excluded even when one is not present on Xbox.
    ready=false;
    decltype(owners) scannedOwners;
    decltype(conflicts) scannedConflicts;
    if(!pcCatalog.Scan("Textures",[&](uint32_t key,const Bytes& raw){
      std::string name;size_t base;
      if(!Name(raw,"TXFL",key,name,base))return true;
      const size_t limit=std::min(raw.size(),size_t(512));
      if(base>=limit)return true;
      const uint8_t magic[]={'D','D','S',' '};
      auto at=std::search(raw.begin()+base,raw.begin()+limit,magic,magic+4);
      if(at==raw.begin()+limit)return true;
      const size_t pos=at-raw.begin(),len=raw.size()-pos;
      dds::Info info;
      if(!dds::Parse(raw.data()+pos,len,info))return true;
      wchar_t hash[65]{};if(!digest(raw.data()+pos,UINT(len),hash))return false;
      for(auto& c:name)c=Upper(c);
      if(!scannedOwners.emplace(hash,Owner{key,std::move(name)}).second)
        scannedConflicts.emplace(hash);
      return true;
    }))return false;
    owners.swap(scannedOwners);conflicts.swap(scannedConflicts);
    failed.clear();cache.clear();cacheBytes=0;
    ready=!owners.empty();return ready;
  }
  bool Active()const{return ready;}
  const Catalog& OriginalXboxCatalog()const{return xboxCatalog;}
  bool Convert(const wchar_t* hash,const dds::Info& original,bool same,Bytes& result){
    std::lock_guard<std::mutex> lock(mutex);
    if(!ready||conflicts.count(hash)||failed.count(hash))return false;
    auto owner=owners.find(hash);if(owner==owners.end())return false;
    for(auto it=cache.begin();it!=cache.end();++it)if(it->key==hash){
      result=it->bytes;cache.splice(cache.begin(),cache,it);return true;
    }
    uint32_t key=owner->second.key;Bytes raw,st;
    std::string name;size_t base;
    if(!xboxCatalog.Read("Textures",key,raw)||!Name(raw,"LFXT",key,name,base)||PlatformUi(name)){failed.emplace(hash);return false;}
    for(auto& c:name)c=Upper(c);
    if(name!=owner->second.name){failed.emplace(hash);return false;}
    uint32_t sk=Hash(name+"_STREAM");const Bytes* stream=nullptr;
    const auto* streams=xboxCatalog.Find("TexStreams");
    const auto mode=SelectTextureStream(streams&&streams->count(sk),streamState);
    if(mode==TextureStreamMode::Reject){failed.emplace(hash);return false;}
    const bool residentOnly=mode==TextureStreamMode::ResidentOnly;
    if(mode==TextureStreamMode::Full){
      if(!xboxCatalog.Read("TexStreams",sk,st)){failed.emplace(hash);return false;}
      stream=&st;
    }
    std::wstring diskKey;
    bool loaded=false;
    if(diskCache)try {
      diskKey=DiskKey(hash,raw,stream,residentOnly);
      loaded=ReadDisk(diskKey,original,same,result);
    } catch(...) {}
    if(!loaded){
      dds::Info shape;
      if(!Decode(raw,key,stream,result,residentOnly)||!dds::Parse(result.data(),result.size(),shape)||
         !dds::Upgrade(original,shape,same)){failed.emplace(hash);return false;}
      if(diskCache)try {WriteDisk(diskKey,result);}catch(...) {}
    }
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
