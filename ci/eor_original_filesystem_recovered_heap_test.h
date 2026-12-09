#pragma once
#include "eor_original_filesystem_native_binding.h"
#include "eor_native_special_worker.h"
#include "eor_original_vm_heap_backend.h"
#include "eor_original_dataset_reader.h"
#include "eor_original_dataset_compressed_stream.h"
#include <cstring>
#include <array>
#include <atomic>
#include <source_location>
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>

inline void TestOriginalNativeFileSystemRecoveredHeap(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Backing{
    std::map<U,std::vector<std::byte>> blocks;U reports=0;std::vector<U> locks;
    static void Check(bool b,const std::source_location loc=std::source_location::current()){if(!b){std::fprintf(stderr,"check failed at %u\n",loc.line());std::abort();}}
    Backing(){blocks[0x82000000u].resize(0x74000u);blocks[0x82ed2000u].resize(0x2000u);blocks[0x100000u].resize(0x400040u);blocks[0x10000u].resize(0x40000u);blocks[0x82e68000u].resize(0x1000u);}
    std::span<std::byte> WriteSpan(U a,U n){auto i=blocks.upper_bound(a);if(i==blocks.begin())return {};--i;auto offset=a-i->first;if(offset>i->second.size()||n>i->second.size()-offset)return {};return std::span<std::byte>(i->second).subspan(offset,n);}
    std::span<const std::byte> ReadSpan(U a,U n){return WriteSpan(a,n);}
    U ReadByte(U a){auto s=ReadSpan(a,1u);Check(s.size()==1u);return std::to_integer<U>(s[0]);}
    U ReadWord(U a){auto s=ReadSpan(a,4u);Check(s.size()==4u);U v=0;for(auto b:s)v=(v<<8u)|std::to_integer<U>(b);return v;}
    void WriteByte(U a,U v){auto s=WriteSpan(a,1u);Check(s.size()==1u);s[0]=std::byte(v&255u);}
    void WriteWord(U a,U v){auto s=WriteSpan(a,4u);Check(s.size()==4u);for(unsigned i=0;i<4u;++i)s[i]=std::byte((v>>(24u-i*8u))&255u);}
    void Put(U p,const std::string& s){for(U i=0;i<s.size();++i)WriteByte(p+i,static_cast<unsigned char>(s[i]));WriteByte(p+static_cast<U>(s.size()),0u);}
    std::string Text(U p){std::string s;for(U i=0;i<260u;++i){auto c=ReadByte(p+i);if(!c)return s;s+=static_cast<char>(c);}std::abort();}
    static constexpr U HeapManager(){return 0x82ed2cc8u;}
    static constexpr U PoolManager(){return 0x1a000u;}
    U ReadHalf(U a){return (ReadByte(a)<<8u)|ReadByte(a+1u);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8u);WriteByte(a+1u,v);}
    void ZeroVmHeapBytes(U a,U n){auto s=WriteSpan(a,n);Check(s.size()==n);std::fill(s.begin(),s.end(),std::byte{0});}
    void MoveVmArenaBytes(U d,U s,U n){auto to=WriteSpan(d,n);auto from=ReadSpan(s,n);Check(to.size()==n&&from.size()==n);std::memmove(to.data(),from.data(),n);}
    void LockVmHeap(U a,U t){Check((a==HeapManager()+44u||a==HeapManager()+72u||a==PoolManager()+244u)&&(t==0u||t==0xffffffffu));locks.push_back(a);}
    void UnlockVmHeap(U a){auto it=std::find(locks.rbegin(),locks.rend(),a);Check(it!=locks.rend());locks.erase(std::next(it).base());}
    U ResolveVmPoolManager(){return PoolManager();}
    void ReleaseVmDescriptorPool(U,U,U){std::abort();}
    OriginalVmHeapArenaBackend<Backing,true,true,true> heap{*this,HeapManager()};
    OriginalFileSystemHeapServices<decltype(heap)> alloc{heap,HeapManager(),0x10700u};
    void InitializeHeap(){
      WriteByte(0x82ed2ac0u,1u);
      InitializeOriginalVmHeapRegion(HeapManager(),0x100000u,0x400040u,1u,*this);
      WriteWord(PoolManager()+216u,0xffffffffu);WriteWord(PoolManager()+232u,28u);WriteByte(HeapManager(),1u);
      Check(ReadWord(HeapManager()+104u)==1u&&locks.empty());
    }
    void CheckHeapRetired(){
      const U h=HeapManager(),m=PoolManager(),arena=h+4u;
      Check(!ReadWord(h+228u)&&locks.empty());
      heap.ReclaimHeap(h,1u,1u);
      Check(!ReadWord(m+220u)&&!ReadWord(m+236u)&&!ReadWord(h+104u)&&!ReadWord(h+112u)&&locks.empty());
      for(U i=0;i<53u;++i)Check(!ReadWord(m+4u*i));
      // The original retains the aligned-tail reserve block (64 bytes).
      auto p=ReadWord(arena+8u),end=ReadWord(arena+12u),prev=0u;U allocated=0,free=0;
      while(p<end){Check(ReadWord(p)==prev);auto word=ReadWord(p+4u),size=word&0x7fffffffu;Check(size>=16u&&size<=end-p);if(word&0x80000000u)++free;else{++allocated;Check(p+size==end&&size==72u);}prev=p;p+=size;}
      Check(p==end&&allocated==1u&&free==1u&&ReadWord(arena)==ReadWord(arena+4u));
      U n=0;for(auto d=ReadWord(h+196u);d;d=ReadWord(d)){Check(d>=0x100000u&&d<0x100000u+kOriginalVmDescriptorBytes&&(d-0x100000u)%12u==0u&&++n<=kOriginalVmDescriptorCount);}
      Check(n==kOriginalVmDescriptorCount);
    }
    U AllocateVmValue(U n,U b){return alloc.AllocateVmValue(n,b);}void ReleaseVmValue(U p,U n,U b){alloc.ReleaseVmValue(p,n,b);}
    U CallOriginalFileSystemAllocateRecord(U n){return alloc.CallOriginalFileSystemAllocateRecord(n);}void CallOriginalFileSystemFreeRecord(U p){alloc.CallOriginalFileSystemFreeRecord(p);}
    U CallOriginalArchivePathAllocate(U n){return alloc.CallOriginalArchivePathAllocate(n);}void CallOriginalArchivePathFree(U p){alloc.CallOriginalArchivePathFree(p);}
    U CallOriginalSharedBufferAllocate(U n,U a){return alloc.CallOriginalSharedBufferAllocate(n,a);}void CallOriginalSharedBufferFree(U p){alloc.CallOriginalSharedBufferFree(p);}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){return alloc.CallOriginalDisposalDescriptorAllocate(a,b,n,align);}void CallOriginalDisposalDescriptorRelease(U d){alloc.CallOriginalDisposalDescriptorRelease(d);}
    U AllocateVmStringPool(U n,U b){return AllocateVmValue(n,b);}
    void ReleaseVmStringPool(U p,U n,U b){ReleaseVmValue(p,n,b);}
    U AllocateVmStringHeap(U a,U b,U n){return CallOriginalDisposalDescriptorAllocate(a,b,n,4u);}
    void ReleaseVmStringHeap(U p){CallOriginalDisposalDescriptorRelease(p);}
    void CopyVmStringBytes(U d,U s,U n){CopyOriginalFileStreamBytes(d,s,n);}
    U current_id=1u,publishes=0u,destroys=0u;
    bool native_threads=false;
    U CallOriginalThreadCurrentId(){if(!native_threads)return current_id;static std::atomic<U> ids{1u};thread_local const U id=ids.fetch_add(1u);return id;}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(p>=0x100000u+kOriginalVmDescriptorRegionBytes&&ReadWord(p)==0x18000u);if(f==1u)++publishes;else if(f==2u){++destroys;ReleaseVmValue(p,64u,11u);}else Check(f==3u);}
    void LockOriginalDisposalTicket(U a,U t){Check(t==0xffffffffu&&std::find(locks.begin(),locks.end(),a)==locks.end());locks.push_back(a);}void UnlockOriginalDisposalTicket(U a){Check(!locks.empty()&&locks.back()==a);locks.pop_back();}
    void CallOriginalFileSystemInitializeAllocator(){std::abort();}void CallOriginalFileSystemLockInit(U){std::abort();}void CallOriginalFileSystemRegisterExit(U){std::abort();}
    void CallOriginalFileStreamSplitPath(U p,U drive,U dir,U stem,U ext){auto s=Text(p);auto slash=s.find_last_of("/\\");auto start=slash==std::string::npos?0u:slash+1u;auto dot=s.find_last_of('.');if(dot==std::string::npos||dot<start)dot=s.size();auto prefix=s.size()>1u&&s[1]==':'?2u:0u;Put(drive,s.substr(0,prefix));Put(dir,s.substr(prefix,start-prefix));Put(stem,s.substr(start,dot-start));Put(ext,s.substr(dot));}
    U CallOriginalFileStreamErrorCode(){return 5u;}void CallOriginalFileStreamReport(U){++reports;}
    void CopyOriginalFileStreamBytes(U d,U s,U n){auto from=ReadSpan(s,n);auto to=WriteSpan(d,n);Check(from.size()==n&&to.size()==n);std::copy(from.begin(),from.end(),to.begin());}
  };
  struct CompressedOps:OriginalNativeFileSystemBinding<Backing>{
    using U=std::uint32_t;
    using OriginalNativeFileSystemBinding<Backing>::OriginalNativeFileSystemBinding;
    void CallOriginalCompressedRegister(U p){(void)RegisterOriginalFileStream(p,*this);}
    void CallOriginalCompressedUnregister(U p){UnregisterOriginalFileStreamWithForget(p,*this,[&](U b,U stream){ForgetOriginalSharedFileBuffer(b,stream,*this);});}
    U CallOriginalCompressedStreamMode(U f,U p){return CallOriginalFileStreamMode(f,p);}
    void CopyOriginalCompressedBytes(U d,U s,U n){CopyOriginalFileStreamBytes(d,s,n);}
    // This test contains only raw blocks. Compressed input must not be
    // silently treated as decoded bytes by an invented codec.
    U CallOriginalCompressedCodecConstruct(U){std::abort();}
    void CallOriginalCompressedDecode(U,U,U,U){std::abort();}
    void CallOriginalCompressedCodecDestroy(U){std::abort();}
  };
  namespace fsys=std::filesystem;
  struct Temp{fsys::path path;Temp(){std::random_device rd;for(unsigned i=0;i<100u;++i){path=fsys::temp_directory_path()/("hulk-eor-"+std::to_string(rd()));if(fsys::create_directory(path))return;}std::abort();}~Temp(){std::error_code ec;fsys::remove_all(path,ec);}} temp;
  auto filename=temp.path/"payload.arc",missing=temp.path/"missing.arc";
#ifndef _WIN32
  auto large=temp.path/"large.arc";
#endif
  std::vector<unsigned char> payload(70019u);for(U i=0;i<payload.size();++i)payload[i]=static_cast<unsigned char>(i*13u+(i>>8u));
  {std::ofstream f(filename,std::ios::binary);f.write(reinterpret_cast<const char*>(payload.data()),static_cast<std::streamsize>(payload.size()));Backing::Check(bool(f));}
  constexpr U fs=OriginalFileSystemStorage,slot=0x10800u,path=0x11000u,fmt=0x11200u,dst=0x20000u;
  for(U type=0;type<3u;++type){
    CompressedOps o(0x10000u,0x10400u,0x10500u,0x10600u);
    o.InitializeHeap();
    o.WriteWord(OriginalFileSystemGlobal,fs);o.WriteWord(fs,OriginalFileSystemVtable);o.WriteWord(OriginalFileSystemVtable+12u,0x826ce030u);o.WriteWord(OriginalFileSystemVtable+4u,0x826f4908u);o.WriteWord(OriginalFileSystemVtable+8u,0x826f4148u);
    for(U vt:{0x82073a48u,0x82073aa0u}){const bool b=vt==0x82073aa0u;o.WriteWord(vt,b?0x826f5d18u:0x826f57d0u);o.WriteWord(vt+4u,b?0x826f6198u:0x826f5200u);o.WriteWord(vt+8u,b?0x826f5bb0u:0x826f52a0u);o.WriteWord(vt+16u,b?0x826f5b80u:0x826f53a8u);o.WriteWord(vt+12u,b?0x826f5bb8u:0x826f52d8u);o.WriteWord(vt+28u,0x826f5488u);o.WriteWord(vt+40u,0x826f54a8u);o.WriteWord(vt+72u,b?0x826f5e80u:0x826f51a8u);}
    o.WriteWord(0x82073a94u,0u);o.WriteWord(0x82073a98u,1u);o.WriteWord(0x82073a9cu,2u);
    o.Put(0x82073a2cu,"r+b");o.Put(0x82073a28u,"r+");o.Put(0x82002dd0u,"rb");o.Put(0x82002e4cu,"r");o.Put(0x82073a24u,"w+b");o.Put(0x82073a20u,"w+");o.Put(0x82072f00u,"wb");o.Put(0x8204836cu,"w");
    o.Put(path,filename.string());o.Put(fmt,"rb");
    Backing::Check(o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type));U p=o.ReadWord(slot),handle=o.ReadWord(p+792u);
    Backing::Check(o.Handles().Count()==1u&&!o.Shutdown(fs)&&OriginalFileStreamSize(p,0x10600u,o)==payload.size());
    const auto buffer_token=o.ReadWord(p+796u);
    if(type==1u)Backing::Check(!buffer_token&&o.ReadWord(p+812u)&&!o.ReadWord(Backing::HeapManager()+228u));
    else Backing::Check(buffer_token>=0x100000u&&buffer_token<0x100000u+kOriginalVmDescriptorBytes&&!(buffer_token&1u)&&!(o.ReadWord(buffer_token)&63u)&&o.ReadWord(Backing::HeapManager()+228u)==1u);
    Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type)&&o.ReadWord(slot)==p&&o.Handles().Count()==1u);
    Backing::Check(SeekOriginalBufferedFileStream(p,65530u,0u,o)==65530u&&o.Read(p,dst,32u)==32u);
    for(U i=0;i<32u;++i)Backing::Check(o.ReadByte(dst+i)==payload[65530u+i]);
    Backing::Check(SeekOriginalBufferedFileStream(p,70016u,0u,o)==70016u&&o.Read(p,dst,20u)==3u&&o.Read(p,dst,20u)==0u);
    Backing::Check(o.Read(p,0xfffffff0u,32u)==0u);
    CloseOriginalFileSystemStream(slot,o);Backing::Check(!o.ReadWord(slot)&&!o.Handles().Count()&&!o.Handles().Close(handle));
    // Real serialized reader over the recovered file and heap backends.
    // Reuse source vtables and verify the original 80-byte truncation quirk.
    constexpr U reader=0x24000u,namebuf=0x24200u,nameword=0x24700u,token=0x24704u;
    o.WriteWord(OriginalReaderVtable+4u,0x826d8ef8u);o.WriteWord(OriginalReaderVtable+8u,0x826d8da8u);o.WriteWord(OriginalReaderVtable+12u,0x826d8e48u);
    std::vector<unsigned char> names(65530u,0xabu);
    for(U n:{0u,79u,80u,125u,126u,150u,1024u}){for(U i=0;i<n;++i)names.push_back(static_cast<unsigned char>('A'+i%26u));names.push_back(0u);}
    for(U i=0;i<129u;++i){names.push_back(static_cast<unsigned char>(0x40u+i%3u));names.push_back(static_cast<unsigned char>(i+1u));}names.push_back(0u);names.push_back(0u);
    auto namesfile=temp.path/"names.arc";
    {std::ofstream f(namesfile,std::ios::binary);f.write(reinterpret_cast<const char*>(names.data()),static_cast<std::streamsize>(names.size()));Backing::Check(bool(f));}
    o.Put(path,namesfile.string());Backing::Check(o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type));p=o.ReadWord(slot);
    ConstructOriginalDatasetReader(reader,o);AttachOriginalDatasetReader(reader,p,0x1234u,65530u,0u,o);
    auto read=[&](U f,U r,U d,U n){Backing::Check(f==0x826d8da8u);return ReadOriginalDatasetReader(r,d,n,o);};
    o.WriteWord(token,kOriginalEmptyString);U pos=65530u;
    for(U n:{0u,79u,80u,125u,126u,150u,1024u}){
      Backing::Check(ReadOriginalDatasetResourceName(reader,token,namebuf,nameword,o,read)==reader);
      pos+=n+1u;Backing::Check(TellOriginalDatasetReader(reader,o)==pos);
      const U length=n==1024u?79u:n;auto value=o.ReadWord(token);
      if(!length)Backing::Check(value==kOriginalEmptyString);
      else{const U data=ResolveOriginalVmString(value,o);for(U i=0;i<length;++i)Backing::Check(o.ReadByte(data+i)==static_cast<U>('A'+i%26u));Backing::Check(!o.ReadByte(data+length));Backing::Check(length<=125u?bool(value&2u):!(value&3u));}
    }
    ClearOriginalVmStringStorage(token,o);
    Backing::Check(ReadOriginalDatasetWideName(reader,namebuf,128u,nameword,o,read)==130u&&o.ReadHalf(namebuf+254u)==0u);
    Backing::Check(TellOriginalDatasetReader(reader,o)==names.size()&&ReadOriginalDatasetName(reader,namebuf,128u,nameword,o,read)==1u&&!o.ReadByte(namebuf));
    AttachOriginalDatasetReader(reader,p,0u,65530u,0u,o);Backing::Check(ReadOriginalDatasetReader(reader,0u,16u,o)==16u&&TellOriginalDatasetReader(reader,o)==65546u);
    Backing::Check(!WriteOriginalDatasetReader(reader,namebuf,1u,o));
    DestroyOriginalDatasetReader(reader,o);Backing::Check(o.Handles().Count()==1u);
    ConstructOriginalDatasetReader(reader,o);AttachOriginalDatasetReader(reader,p,0u,0u,1u,o);
    o.WriteWord(slot,0u);DestroyOriginalDatasetReader(reader,o);Backing::Check(!o.Handles().Count()&&!o.ReadWord(fs+20u));fsys::remove(namesfile);
    // Actual block framing with raw (size-word zero) payloads. The physical
    // stream crosses 64KiB in the first header; logical position excludes
    // each 8-byte frame header. Wrapper and buffer are borrowed/owned apart.
    constexpr U cap=4096u,base=65530u,wrapper=0x24800u,block_scratch=0x24840u;
    const auto blockfile=temp.path/"blocks.arc";
    auto sample=[](U i){return static_cast<unsigned char>(i*17u+(i>>8u));};
    {std::ofstream f(blockfile,std::ios::binary);std::string prefix(base,'x');f.write(prefix.data(),static_cast<std::streamsize>(prefix.size()));
      for(U block=0;block<5u;++block){const char header[8]={0,0,0,0,0,0,16,0};f.write(header,8);for(U i=0;i<cap;++i)f.put(static_cast<char>(sample(block*cap+i)));}Backing::Check(bool(f));}
    o.Put(path,blockfile.string());Backing::Check(o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type));p=o.ReadWord(slot);
    Backing::Check(o.CallOriginalReaderStreamSeek(o.ReadWord(o.ReadWord(p)+12u),p,base,0u)==base);
    const auto buffer=o.CallOriginalSharedBufferAllocate(cap,16u);Backing::Check(buffer!=0u);
    Backing::Check(ConstructOriginalCompressedStream(wrapper,p,buffer,cap,o)==wrapper&&o.ReadWord(0x82ed3620u)==2u&&o.ReadWord(wrapper+8u)==base);
    U logical=0u;
    for(U n:{3u,4095u,8192u}){Backing::Check(ReadOriginalCompressedStream(wrapper,dst,n,block_scratch,o)==n);for(U i=0;i<n;++i)Backing::Check(o.ReadByte(dst+i)==sample(logical+i));logical+=n;
      Backing::Check(o.ReadWord(wrapper+8u)==base+logical&&o.ReadWord(wrapper+12u)==base+((logical+cap-1u)/cap)*(cap+8u));}
    Backing::Check(SeekOriginalCompressedStream(wrapper,7u,1u,block_scratch,o)==base+logical+7u);logical+=7u;
    Backing::Check(SeekOriginalCompressedStream(wrapper,base+logical+11u,0u,block_scratch,o)==base+logical+11u);logical+=11u;
    Backing::Check(ReadOriginalCompressedStream(wrapper,dst,32u,block_scratch,o)==32u);for(U i=0;i<32u;++i)Backing::Check(o.ReadByte(dst+i)==sample(logical+i));
    DestroyOriginalCompressedStream(wrapper,o);Backing::Check(o.Handles().Count()==1u&&o.ReadWord(0x82ed3620u)==1u);
    o.CallOriginalSharedBufferFree(buffer);CloseOriginalFileSystemStream(slot,o);Backing::Check(!o.Handles().Count()&&!o.ReadWord(fs+20u)&&!o.ReadWord(0x82ed3620u));fsys::remove(blockfile);
    // Exhaust the actual descriptor free list at its source boundary. No
    // synthetic allocator return: the guarded heap sees an empty list.
    const U free_head=o.ReadWord(Backing::HeapManager()+196u);
    o.WriteWord(Backing::HeapManager()+196u,0u);
    Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,0u)&&!o.Handles().Count()&&!o.ReadWord(fs+20u)&&!o.ReadWord(Backing::HeapManager()+228u));
    o.WriteWord(Backing::HeapManager()+196u,free_head);
    // Type 3 opens, then rejects the owned stream. Native cleanup must close.
    Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,3u)&&!o.Handles().Count()&&!o.ReadWord(fs+20u));
    o.Put(path,missing.string());Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type)&&!o.Handles().Count()&&!o.ReadWord(fs+20u));
    o.Put(fmt,"wb");Backing::Check(o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type));p=o.ReadWord(slot);Backing::Check(o.ReadWord(p)==0x82073a48u);
    for(U i=0;i<16u;++i)o.WriteByte(dst+i,payload[i]);
    ConstructOriginalDatasetReader(reader,o);AttachOriginalDatasetReader(reader,p,0u,0u,0u,o);
    Backing::Check(WriteOriginalDatasetReader(reader,dst,16u,o)==16u&&!FlushOriginalFileStreamFailed(p,o)&&TellOriginalDatasetReader(reader,o)==16u&&SeekOriginalFileStream(p,0xfffffff8u,1u,o)==8u);
    DestroyOriginalDatasetReader(reader,o);
    CloseOriginalFileSystemStream(slot,o);{std::ifstream f(missing,std::ios::binary);std::vector<unsigned char> actual((std::istreambuf_iterator<char>(f)),{});Backing::Check(actual.size()==16u&&std::equal(actual.begin(),actual.end(),payload.begin()));}fsys::remove(missing);
#ifndef _WIN32
    {std::ofstream f(large,std::ios::binary);}fsys::resize_file(large,0x100000007ull);o.Put(path,large.string());o.Put(fmt,"rb");Backing::Check(o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type));p=o.ReadWord(slot);Backing::Check(OriginalFileStreamSize(p,0x10600u,o)==0x100000007ull);CloseOriginalFileSystemStream(slot,o);fsys::remove(large);
#endif
    // Real archive owner/index path, not just direct stream factory calls.
    constexpr U owner=0x12000u,node=0x12100u,archive=0x12200u,original=0x12300u;
    o.WriteWord(owner+52u,node);o.WriteWord(node+12u,node);o.WriteWord(node+16u,0u);o.WriteWord(node+24u,archive);o.WriteWord(owner+72u,4096u);
    o.Put(original,filename.string());const auto owned_path=o.CallOriginalArchivePathAllocate(static_cast<U>(filename.string().size()+1u));o.Put(owned_path,filename.string());
    o.WriteWord(archive+8u,owned_path);o.WriteWord(archive+12u,original);o.WriteWord(archive+16u,0xffffffffu);o.WriteWord(archive+24u,1u);
    Backing::Check(o.TryOpenArchive(owner,0u,0u,0x13000u,0x13100u));p=o.ReadWord(archive+32u);handle=o.ReadWord(p+792u);
    Backing::Check(o.TryOpenArchive(owner,0u,0u,0x13000u,0x13100u)&&o.ReadWord(archive+32u)==p&&o.ReadWord(p+792u)==handle&&o.Handles().Count()==1u);
    CloseOriginalDisposalArchiveWithServices(owner,0u,0x13000u,o,o);
    ReleaseOriginalArchivePath(o.ReadWord(archive+8u),o);
    constexpr U special=0x82e68584u,service=0x15000u;
    constexpr U n0=0x15100u,n1=0x15200u,a0=0x15300u,a1=0x15400u,t0=0x15500u;
    o.WriteWord(service+12u,2u);o.WriteWord(special+52u,n0);o.WriteWord(n0+12u,n1);o.WriteWord(n0+16u,n1);o.WriteWord(n0+24u,a0);o.WriteWord(n1+12u,n0);o.WriteWord(n1+16u,0u);o.WriteWord(n1+24u,a1);
    o.Put(0x16000u,filename.string());o.WriteWord(a0+16u,0xffffffffu);o.WriteWord(a0+24u,1u);o.WriteWord(a0+28u,t0);
    OriginalDisposalResourceServices<decltype(o)> resources(o);
    auto open=[&](U a,U i,U m){return o.TryOpenArchive(a,i,m,0x13000u,0x13100u);};
    // Real worker, real native file handles, actual archive mode changes.
    // Resource construction itself is still a fixture callback.
    auto alternate=temp.path/"PAYLOAD1.ARC";
    {std::ofstream f(alternate,std::ios::binary);for(auto c:payload)f.put(static_cast<char>(c^255u));Backing::Check(bool(f));}
    o.WriteWord(n0+12u,n0);o.WriteWord(n0+16u,0u);o.WriteWord(special+52u,n0);
    o.Put(0x16400u,temp.path.string()+"/");o.Put(0x16600u,"payload");o.Put(0x82063468u,".arc");
    o.WriteWord(special+48u,0x16600u);o.WriteWord(a0+4u,0x16400u);o.WriteWord(a0+12u,0x16000u);
    auto raw=o.CallOriginalArchivePathAllocate(static_cast<U>(filename.string().size()+1u));o.Put(raw,filename.string());o.WriteWord(a0+8u,raw);
    constexpr U kbase=100u,vt=0x18000u;std::array<U,8> loaded{};
    o.WriteWord(vt+40u,1u);o.WriteWord(vt+60u,2u);o.WriteWord(vt+64u,3u);o.WriteWord(t0,8u);
    for(U i=0;i<8u;++i){o.WriteWord(t0+4u*(1u+i),kbase+i);const auto m=t0+4u*(9u+3u*i);o.WriteWord(m,65530u+i);o.WriteWord(m+4u,32u);o.WriteWord(m+8u,i&1u);}
    o.native_threads=true;const auto producer_id=o.CallOriginalThreadCurrentId();U loads=0u;
    auto load=[&](U a,U r){
      Backing::Check(a==special&&o.ReadWord(r+4u)==1u&&o.CallOriginalThreadCurrentId()!=producer_id&&o.CallOriginalThreadCurrentId()==o.ReadWord(service+12u));
      const auto d=OriginalDisposalArrayData(o.ReadWord(r),o),stream=o.ReadWord(d),off=o.ReadWord(d+4u),n=o.ReadWord(d+8u);
      Backing::Check(off>=65530u&&off<65538u&&n==32u&&stream==o.ReadWord(a0+32u));const auto index=off-65530u;
      Backing::Check(o.ReadWord(a0+16u)==(index&1u)&&SeekOriginalBufferedFileStream(stream,off,0u,o)==off&&o.Read(stream,dst,n)==n);
      for(U i=0;i<n;++i)Backing::Check(o.ReadByte(dst+i)==(payload[off+i]^((index&1u)?255u:0u)));
      // Fixture resource class; its allocation and final destruction use
      // the recovered pool, not fixed resource addresses or malloc.
      Backing::Check(!loaded[index]);const auto obj=o.AllocateVmValue(64u,11u);Backing::Check(obj!=0u);
      o.WriteWord(obj,vt);o.WriteWord(obj+16u,1u);loaded[index]=obj;
      ++loads;return obj;
    };
    NativeSpecialWorker worker(o,load,service,0x19000u,0x19100u,4u);Backing::Check(worker.Start());
    std::vector<std::thread> threads;
    for(U t=0;t<4u;++t)threads.emplace_back([&,t]{for(U i=0;i<16u;++i){const auto index=(i+t)%8u;const bool blocking=(i+t)%3u!=0u;const auto res=worker.SubmitWithExclusiveOpen(special,kbase+index,0u,0u,blocking,open);Backing::Check(res.admission==NativeSpecialAdmission::Queued&&res.resource==(blocking?loaded[index]:0u));}});
    for(auto& th:threads){th.join();}Backing::Check(worker.Stop()&&loads==8u&&o.publishes==8u&&!o.ReadWord(special+40u));
    for(U i=0;i<8u;++i){const auto r=loaded[i];Backing::Check(o.ReadWord(r+16u)==8u);for(U j=0;j<8u;++j)resources.Release(r);}
    Backing::Check(o.destroys==8u&&!o.ReadWord(special+32u)&&o.Handles().Count()==1u);
    CloseOriginalDisposalArchiveWithServices(special,0u,0x13000u,o,o);ReleaseOriginalArchivePath(o.ReadWord(a0+8u),o);
    Backing::Check(!o.Handles().Count()&&!o.ReadWord(fs+20u)&&o.Shutdown(fs)&&!o.Shutdown(fs)&&o.blocks.size()==5u&&o.locks.empty());
    o.CheckHeapRetired();
  }
}
