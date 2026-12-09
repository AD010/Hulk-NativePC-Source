#pragma once
#include "eor_original_filesystem_native_binding.h"
#include "eor_native_special_worker.h"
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

inline void TestOriginalNativeFileSystemBinding(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Backing{
    std::map<U,std::vector<std::byte>> blocks;U next=0x100000u,reports=0,fail_size=0,fail_at=0,alloc_attempts=0;std::vector<U> locks;
    static void Check(bool b,const std::source_location loc=std::source_location::current()){if(!b){std::fprintf(stderr,"check failed at %u\n",loc.line());std::abort();}}
    Backing(){blocks[0x82000000u].resize(0x74000u);blocks[0x82ed3000u].resize(0x1000u);blocks[0x10000u].resize(0x40000u);blocks[0x82e68000u].resize(0x1000u);}
    std::span<std::byte> WriteSpan(U a,U n){auto i=blocks.upper_bound(a);if(i==blocks.begin())return {};--i;auto offset=a-i->first;if(offset>i->second.size()||n>i->second.size()-offset)return {};return std::span<std::byte>(i->second).subspan(offset,n);}
    std::span<const std::byte> ReadSpan(U a,U n){return WriteSpan(a,n);}
    U ReadByte(U a){auto s=ReadSpan(a,1u);Check(s.size()==1u);return std::to_integer<U>(s[0]);}
    U ReadWord(U a){auto s=ReadSpan(a,4u);Check(s.size()==4u);U v=0;for(auto b:s)v=(v<<8u)|std::to_integer<U>(b);return v;}
    void WriteByte(U a,U v){auto s=WriteSpan(a,1u);Check(s.size()==1u);s[0]=std::byte(v&255u);}
    void WriteWord(U a,U v){auto s=WriteSpan(a,4u);Check(s.size()==4u);for(unsigned i=0;i<4u;++i)s[i]=std::byte((v>>(24u-i*8u))&255u);}
    void Put(U p,const std::string& s){for(U i=0;i<s.size();++i)WriteByte(p+i,static_cast<unsigned char>(s[i]));WriteByte(p+static_cast<U>(s.size()),0u);}
    std::string Text(U p){std::string s;for(U i=0;i<260u;++i){auto c=ReadByte(p+i);if(!c)return s;s+=static_cast<char>(c);}std::abort();}
    U Alloc(U n){++alloc_attempts;if(fail_size==n||alloc_attempts==fail_at)return 0u;auto p=next;next+=(n+255u)&~255u;Check(blocks.emplace(p,std::vector<std::byte>(n)).second);return p;}
    void Free(U p){if(p)Check(p>=0x100000u&&blocks.erase(p)==1u);}
    // The fixture provides real bounded host storage, but not the game heap.
    // Exercise the production heap ABI adapter rather than bypassing it.
    struct Heap{Backing& o;
      U AcquireSmallPool(U n,U b){Check((n==b&&(n==12u||n==28u||n==32u||n==36u))||(n==796u&&b==1u)||(n==824u&&b==29u));return o.Alloc(n);}
      void ReleaseSmallPool(U p,U n,U b){Check((n==b||(n==796u&&b==1u)||(n==824u&&b==29u))&&o.blocks.at(p).size()==n);o.Free(p);}
      U AllocateVmRaw(U n,U a,U m,U e){Check((a==4u||a==64u)&&!m&&e==1u);return o.Alloc(n);}
      void ReleaseVmRawAllocation(U p){o.Free(p);}
      U AllocateGuarded(U h,U a,U b,U n,U align,U m,U e,U scratch){Check(h==0x82ed2cc8u&&!a&&!b&&((n==65536u&&align==64u)||((n==12u||n==24u)&&align==4u))&&!m&&!e&&scratch==0x10700u);const auto p=o.Alloc(n);return p?p|1u:0u;}
      void Release(U h,U d){Check(h==0x82ed2cc8u);o.Free(d&~1u);}
    } heap{*this};
    OriginalFileSystemHeapServices<Heap> alloc{heap,0x82ed2cc8u,0x10700u};
    U AllocateVmValue(U n,U b){return alloc.AllocateVmValue(n,b);}void ReleaseVmValue(U p,U n,U b){alloc.ReleaseVmValue(p,n,b);}
    U CallOriginalFileSystemAllocateRecord(U n){return alloc.CallOriginalFileSystemAllocateRecord(n);}void CallOriginalFileSystemFreeRecord(U p){alloc.CallOriginalFileSystemFreeRecord(p);}
    U CallOriginalArchivePathAllocate(U n){return alloc.CallOriginalArchivePathAllocate(n);}void CallOriginalArchivePathFree(U p){alloc.CallOriginalArchivePathFree(p);}
    U CallOriginalSharedBufferAllocate(U n,U a){return alloc.CallOriginalSharedBufferAllocate(n,a);}void CallOriginalSharedBufferFree(U p){alloc.CallOriginalSharedBufferFree(p);}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){return alloc.CallOriginalDisposalDescriptorAllocate(a,b,n,align);}void CallOriginalDisposalDescriptorRelease(U d){alloc.CallOriginalDisposalDescriptorRelease(d);}
    U current_id=1u,publishes=0u,destroys=0u;
    bool native_threads=false;
    U CallOriginalThreadCurrentId(){if(!native_threads)return current_id;static std::atomic<U> ids{1u};thread_local const U id=ids.fetch_add(1u);return id;}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(p>=0x17000u&&p<0x17200u);if(f==1u)++publishes;else if(f==2u)++destroys;else Check(f==3u);}
    void LockOriginalDisposalTicket(U a,U t){Check(t==0xffffffffu&&std::find(locks.begin(),locks.end(),a)==locks.end());locks.push_back(a);}void UnlockOriginalDisposalTicket(U a){Check(!locks.empty()&&locks.back()==a);locks.pop_back();}
    void CallOriginalFileSystemInitializeAllocator(){std::abort();}void CallOriginalFileSystemLockInit(U){std::abort();}void CallOriginalFileSystemRegisterExit(U){std::abort();}
    void CallOriginalFileStreamSplitPath(U p,U drive,U dir,U stem,U ext){auto s=Text(p);auto slash=s.find_last_of("/\\");auto start=slash==std::string::npos?0u:slash+1u;auto dot=s.find_last_of('.');if(dot==std::string::npos||dot<start)dot=s.size();auto prefix=s.size()>1u&&s[1]==':'?2u:0u;Put(drive,s.substr(0,prefix));Put(dir,s.substr(prefix,start-prefix));Put(stem,s.substr(start,dot-start));Put(ext,s.substr(dot));}
    U CallOriginalFileStreamErrorCode(){return 5u;}void CallOriginalFileStreamReport(U){++reports;}
    void CopyOriginalFileStreamBytes(U d,U s,U n){auto from=ReadSpan(s,n);auto to=WriteSpan(d,n);Check(from.size()==n&&to.size()==n);std::copy(from.begin(),from.end(),to.begin());}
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
    OriginalNativeFileSystemBinding<Backing> o(0x10000u,0x10400u,0x10500u,0x10600u);
    o.WriteWord(OriginalFileSystemGlobal,fs);o.WriteWord(fs,OriginalFileSystemVtable);o.WriteWord(OriginalFileSystemVtable+12u,0x826ce030u);o.WriteWord(OriginalFileSystemVtable+4u,0x826f4908u);o.WriteWord(OriginalFileSystemVtable+8u,0x826f4148u);
    for(U vt:{0x82073a48u,0x82073aa0u}){const bool b=vt==0x82073aa0u;o.WriteWord(vt,b?0x826f5d18u:0x826f57d0u);o.WriteWord(vt+4u,b?0x826f6198u:0x826f5200u);o.WriteWord(vt+12u,b?0x826f5bb8u:0x826f52d8u);o.WriteWord(vt+28u,0x826f5488u);o.WriteWord(vt+40u,0x826f54a8u);o.WriteWord(vt+72u,b?0x826f5e80u:0x826f51a8u);}
    o.WriteWord(0x82073a94u,0u);o.WriteWord(0x82073a98u,1u);o.WriteWord(0x82073a9cu,2u);
    o.Put(0x82073a2cu,"r+b");o.Put(0x82073a28u,"r+");o.Put(0x82002dd0u,"rb");o.Put(0x82002e4cu,"r");o.Put(0x82073a24u,"w+b");o.Put(0x82073a20u,"w+");o.Put(0x82072f00u,"wb");o.Put(0x8204836cu,"w");
    o.Put(path,filename.string());o.Put(fmt,"rb");
    // Fail each allocation in default registry initialization, then retry.
    const auto before_init=o.blocks;U failed_init=0u;
    o.fail_at=o.alloc_attempts+1u;Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type)&&o.blocks==before_init&&!o.Handles().Count());
    for(U i=1u;i<=79u;++i){
      o.fail_at=o.alloc_attempts+i;
      if(InitializeNativeFileSystemGuarded(fs,0u,0xffffffffu,o)){Backing::Check(i==failed_init+1u);break;}
      ++failed_init;Backing::Check(o.blocks==before_init&&!o.Handles().Count()&&!o.ReadWord(slot));
    }
    Backing::Check(failed_init>0u&&failed_init<79u&&o.ReadByte(fs+52u));o.fail_at=0u;
    std::fprintf(stderr,"default registry allocation failures tested: %u\n",failed_init);
    const auto initialized=o.blocks;
    for(U fail:{12u,824u}){o.fail_size=fail;Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type)&&!o.Handles().Count()&&!o.ReadWord(fs+20u)&&!o.ReadWord(0x82ed3620u)&&o.blocks.size()==initialized.size());o.fail_size=0u;}
    o.Put(fmt,"wb");o.fail_size=796u;Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type)&&!o.Handles().Count()&&!o.ReadWord(fs+20u)&&!o.ReadWord(0x82ed3620u)&&o.blocks.size()==initialized.size());o.fail_size=0u;o.Put(fmt,"rb");
    Backing::Check(o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type));U p=o.ReadWord(slot),handle=o.ReadWord(p+792u);
    Backing::Check(o.Handles().Count()==1u&&!o.Shutdown(fs)&&OriginalFileStreamSize(p,0x10600u,o)==payload.size());
    Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type)&&o.ReadWord(slot)==p&&o.Handles().Count()==1u);
    Backing::Check(SeekOriginalBufferedFileStream(p,65530u,0u,o)==65530u&&o.Read(p,dst,32u)==32u);
    for(U i=0;i<32u;++i)Backing::Check(o.ReadByte(dst+i)==payload[65530u+i]);
    Backing::Check(SeekOriginalBufferedFileStream(p,70016u,0u,o)==70016u&&o.Read(p,dst,20u)==3u&&o.Read(p,dst,20u)==0u);
    Backing::Check(o.Read(p,0xfffffff0u,32u)==0u);
    CloseOriginalFileSystemStream(slot,o);Backing::Check(!o.ReadWord(slot)&&!o.Handles().Count()&&!o.Handles().Close(handle));
    // Type 3 opens, then rejects the owned stream. Native cleanup must close.
    Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,3u)&&!o.Handles().Count()&&!o.ReadWord(fs+20u));
    o.Put(path,missing.string());Backing::Check(!o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type)&&!o.Handles().Count()&&!o.ReadWord(fs+20u));
    o.Put(fmt,"wb");Backing::Check(o.Open(fs,slot,path,fmt,0u,1u,0u,8u,type));p=o.ReadWord(slot);Backing::Check(o.ReadWord(p)==0x82073a48u);
    for(U i=0;i<16u;++i)o.WriteByte(dst+i,payload[i]);
    Backing::Check(WriteOriginalFileStream(p,dst,16u,0x10600u,o)==16u&&!FlushOriginalFileStreamFailed(p,o)&&TellOriginalFileStream(p,o)==16u&&SeekOriginalFileStream(p,0xfffffff8u,1u,o)==8u);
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
    // Compare the one-allocation native path builder against the recovered
    // 825B6710 algorithm, including signed decimal suffixes and ASCII case.
    constexpr U comparison=0x13200u,base=0x13400u,prefix=0x13600u,original_name=0x13800u;
    o.Put(0x82063468u,".arc");o.Put(original_name,"Keep/Original.arc");
    o.WriteWord(comparison+4u,prefix);o.WriteWord(comparison+12u,original_name);
    for(U m:{0u,1u,9u,10u,999u,12345678u,99999999u,0xffffffffu,0xfffffff6u,0xff676981u,10000000u,42u}){
      for(U len:{0u,1u,2u,7u,8u,9u,15u,63u})for(U pre:{0u,1u,5u,23u}){
        std::string stem(len,'a');for(U i=0;i<len;++i)stem[i]=static_cast<char>(i%3u==0u?0x80u:97u+i%26u);
        o.Put(base,stem);o.Put(prefix,std::string(pre,'d'));o.WriteWord(comparison+8u,OriginalArchiveEmptyPath);o.WriteWord(comparison+20u,m);
        Backing::Check(ReconfigureOriginalDisposalArchive(comparison,base,0x13a00u,o));
        const auto native=PrepareNativeArchivePath(comparison,base,m,o);Backing::Check(native&&o.Text(native)==o.Text(o.ReadWord(comparison+8u)));
        ReleaseOriginalArchivePath(native,o);ReleaseOriginalArchivePath(o.ReadWord(comparison+8u),o);
      }
    }
    // The live archive must remain usable after an unsuccessful replacement.
    const auto alternate_name=temp.path/"ALT1.ARC";
    {std::ofstream f(alternate_name,std::ios::binary);for(auto c:payload)f.put(static_cast<char>(c^255u));Backing::Check(bool(f));}
    o.Put(base,"alt");o.Put(prefix,temp.path.string()+"/");o.WriteWord(owner+48u,base);o.WriteWord(archive+4u,prefix);
    const auto saved_path=o.ReadWord(archive+8u);const auto saved_blocks=o.blocks.size();
    auto preserved=[&](){Backing::Check(o.ReadWord(archive+8u)==saved_path&&o.ReadWord(archive+16u)==0u&&o.ReadWord(archive+20u)==0u&&o.ReadWord(archive+32u)==p&&o.ReadWord(p+792u)==handle&&o.Handles().Count()==1u&&o.blocks.size()==saved_blocks&&!o.ReadWord(0x13100u)&&!o.ReadWord(0x82ed362cu));};
    for(U failure:{static_cast<U>(alternate_name.string().size()+1u),12u,824u}){o.fail_size=failure;Backing::Check(!o.TryOpenArchive(owner,0u,1u,0x13000u,0x13100u));preserved();o.fail_size=0u;}
    Backing::Check(!o.TryOpenArchive(owner,0u,2u,0x13000u,0x13100u));preserved();
    Backing::Check(!o.TryOpenArchive(owner,0u,0x80000000u,0x13000u,0x13100u));preserved();
    Backing::Check(!o.TryOpenArchive(owner,0u,1u,0x13000u,0x13000u));preserved();
    o.Put(prefix,std::string(259u,'d'));Backing::Check(!o.TryOpenArchive(owner,0u,1u,0x13000u,0x13100u));preserved();o.Put(prefix,temp.path.string()+"/");
    // Old content is intact, then replacement commits and closes the old handle.
    Backing::Check(o.Read(p,dst,32u)==32u);for(U i=0;i<32u;++i)Backing::Check(o.ReadByte(dst+i)==payload[i]);
    Backing::Check(o.TryOpenArchive(owner,0u,1u,0x13000u,0x13100u)&&o.ReadWord(archive+16u)==1u&&o.Handles().Count()==1u&&!o.Handles().Close(handle));
    p=o.ReadWord(archive+32u);Backing::Check(o.Read(p,dst,32u)==32u);for(U i=0;i<32u;++i)Backing::Check(o.ReadByte(dst+i)==(payload[i]^255u));
    Backing::Check(o.TryOpenArchive(owner,0u,0u,0x13000u,0x13100u));p=o.ReadWord(archive+32u);
    fsys::remove(alternate_name);

    Backing::Check(o.Read(p,dst,32u)==32u);for(U i=0;i<32u;++i)Backing::Check(o.ReadByte(dst+i)==payload[i]);
    CloseOriginalDisposalArchiveWithServices(owner,0u,0x13000u,o,o);
    Backing::Check(!o.Handles().Count()&&!o.ReadWord(archive+32u)&&o.ReadWord(archive+16u)==0xffffffffu);
    o.Put(original,missing.string());Backing::Check(!o.TryOpenArchive(owner,0u,0u,0x13000u,0x13100u)&&!o.ReadWord(archive+32u)&&!o.ReadWord(0x82ed362cu)&&!o.Handles().Count());
    ReleaseOriginalArchivePath(o.ReadWord(archive+8u),o);
    // Native admission: use two real archives and the actual pending tree.
    constexpr U special=0x82e68584u,service=0x15000u,key=0xdeadbeefu;
    constexpr U n0=0x15100u,n1=0x15200u,a0=0x15300u,a1=0x15400u,t0=0x15500u,t1=0x15600u;
    o.WriteWord(service+12u,2u);o.WriteWord(special+52u,n0);o.WriteWord(n0+12u,n1);o.WriteWord(n0+16u,n1);o.WriteWord(n0+24u,a0);o.WriteWord(n1+12u,n0);o.WriteWord(n1+16u,0u);o.WriteWord(n1+24u,a1);
    for(U i=0;i<2u;++i){auto a=i?a1:a0,t=i?t1:t0,name=0x16000u+0x200u*i;auto text=filename.string();o.Put(name,text);auto raw=o.CallOriginalArchivePathAllocate(static_cast<U>(text.size()+1u));o.Put(raw,text);o.WriteWord(a+8u,raw);o.WriteWord(a+12u,name);o.WriteWord(a+16u,0xffffffffu);o.WriteWord(a+24u,1u);o.WriteWord(a+28u,t);o.WriteWord(t,1u);o.WriteWord(t+4u,key);o.WriteWord(t+8u,i*100u);o.WriteWord(t+12u,20u);o.WriteWord(t+16u,0u);}
    OriginalDisposalResourceServices<decltype(o)> resources(o);OriginalOwnerRegistryStorage<decltype(o)> tree(o);
    auto pending=[&](){auto node=FindOriginalDisposalResourceNode(special+40u,key,o);return node?o.ReadWord(node+24u):0u;};
    U queued=0u;bool accept=true;
    auto enqueue=[&](U q,U c,U b){Backing::Check(q==service+3212u&&b==1u);if(!accept)return false;queued=c;return true;};
    auto open=[&](U a,U i,U m){return o.TryOpenArchive(a,i,m,0x13000u,0x13100u);};
    auto submit=[&](){Backing::Check(resources.Reserve(special,key)>0u);return SubmitNativeSpecialRequest(service,special,key,0u,0u,1u,o,open,enqueue);};
    Backing::Check(resources.Reserve(special,key)==1u); // another caller's reservation
    auto old_count=o.blocks.size();
    o.WriteWord(t0+4u,0u);o.WriteWord(t1+4u,0u);auto result=submit();Backing::Check(result.status==NativeSpecialAdmission::NoMatch&&!queued&&pending()==1u&&o.blocks.size()==old_count);o.WriteWord(t0+4u,key);o.WriteWord(t1+4u,key);
    o.current_id=2u;result=submit();Backing::Check(result.status==NativeSpecialAdmission::Invalid&&!queued&&pending()==1u&&o.blocks.size()==old_count);o.current_id=1u;
    o.Put(0x16000u,missing.string());result=submit();Backing::Check(result.status==NativeSpecialAdmission::OpenFailed&&!queued&&pending()==1u&&o.Handles().Count()==1u&&!o.ReadWord(a0+32u)&&o.ReadWord(a1+32u));
    o.Put(0x16000u,filename.string()); // mode0 failure cached path must be explicitly reconfigured
    CloseOriginalDisposalArchiveWithServices(special,0u,0x13000u,o,o);
    old_count=o.blocks.size();
    for(U fail:{36u,12u,24u}){o.fail_size=fail;result=submit();Backing::Check(result.status==NativeSpecialAdmission::AllocationFailed&&!queued&&pending()==1u&&o.blocks.size()==old_count);o.fail_size=0u;}
    accept=false;result=submit();Backing::Check(result.status==NativeSpecialAdmission::QueueRejected&&!queued&&pending()==1u&&o.Handles().Count()==2u);
    old_count=o.blocks.size();
    accept=true;result=submit();Backing::Check(result.status==NativeSpecialAdmission::Queued&&queued&&result.retained_command==queued&&pending()==2u);
    auto req=o.ReadWord(queued+28u),data=OriginalDisposalArrayData(o.ReadWord(req),o);Backing::Check(o.ReadWord(req+4u)==2u&&o.ReadWord(data)==o.ReadWord(a1+32u)&&o.ReadWord(data+4u)==100u&&o.ReadWord(data+12u)==o.ReadWord(a0+32u)&&!o.ReadWord(data+16u));
    // Test-only consumption of accepted command; not a claim of class loader execution.
    DeleteOriginalDisposalResourceRequest(req,o);o.ReleaseVmValue(queued,36u,36u);Backing::Check(ConsumeOriginalDisposalRequest(special,key,o,tree)==2u&&ConsumeOriginalDisposalRequest(special,key,o,tree)==1u&&!pending()&&o.blocks.size()+1u==old_count);
    queued=0u;Backing::Check(resources.Reserve(special,key)==1u);result=SubmitNativeSpecialRequest(service,special,key,0u,0u,0u,o,open,enqueue);Backing::Check(result.status==NativeSpecialAdmission::Queued&&!result.retained_command&&queued&&pending()==1u);DeleteOriginalDisposalResourceRequest(o.ReadWord(queued+28u),o);o.ReleaseVmValue(queued,36u,36u);Backing::Check(ConsumeOriginalDisposalRequest(special,key,o,tree)==1u&&!pending());
    for(U i=0;i<2u;++i){CloseOriginalDisposalArchiveWithServices(special,i,0x13000u,o,o);ReleaseOriginalArchivePath(o.ReadWord((i?a1:a0)+8u),o);}
    // Real worker, real native file handles, actual archive mode changes.
    // Resource construction itself is still a fixture callback.
    auto alternate=temp.path/"PAYLOAD1.ARC";
    {std::ofstream f(alternate,std::ios::binary);for(auto c:payload)f.put(static_cast<char>(c^255u));Backing::Check(bool(f));}
    o.WriteWord(n0+12u,n0);o.WriteWord(n0+16u,0u);o.WriteWord(special+52u,n0);
    o.Put(0x16400u,temp.path.string()+"/");o.Put(0x16600u,"payload");o.Put(0x82063468u,".arc");
    o.WriteWord(special+48u,0x16600u);o.WriteWord(a0+4u,0x16400u);o.WriteWord(a0+12u,0x16000u);
    auto raw=o.CallOriginalArchivePathAllocate(static_cast<U>(filename.string().size()+1u));o.Put(raw,filename.string());o.WriteWord(a0+8u,raw);
    constexpr U kbase=100u,rbase=0x17000u,vt=0x18000u;
    o.WriteWord(vt+40u,1u);o.WriteWord(vt+60u,2u);o.WriteWord(vt+64u,3u);o.WriteWord(t0,8u);
    for(U i=0;i<8u;++i){o.WriteWord(t0+4u*(1u+i),kbase+i);const auto m=t0+4u*(9u+3u*i);o.WriteWord(m,65530u+i);o.WriteWord(m+4u,32u);o.WriteWord(m+8u,i&1u);const auto r=rbase+64u*i;o.WriteWord(r,vt);o.WriteWord(r+16u,1u);}
    o.native_threads=true;const auto producer_id=o.CallOriginalThreadCurrentId();U loads=0u;
    auto load=[&](U a,U r){
      Backing::Check(a==special&&o.ReadWord(r+4u)==1u&&o.CallOriginalThreadCurrentId()!=producer_id&&o.CallOriginalThreadCurrentId()==o.ReadWord(service+12u));
      const auto d=OriginalDisposalArrayData(o.ReadWord(r),o),stream=o.ReadWord(d),off=o.ReadWord(d+4u),n=o.ReadWord(d+8u);
      Backing::Check(off>=65530u&&off<65538u&&n==32u&&stream==o.ReadWord(a0+32u));const auto index=off-65530u;
      Backing::Check(o.ReadWord(a0+16u)==(index&1u)&&SeekOriginalBufferedFileStream(stream,off,0u,o)==off&&o.Read(stream,dst,n)==n);
      for(U i=0;i<n;++i)Backing::Check(o.ReadByte(dst+i)==(payload[off+i]^((index&1u)?255u:0u)));
      ++loads;return rbase+64u*index;
    };
    NativeSpecialWorker worker(o,load,service,0x19000u,0x19100u,4u);Backing::Check(worker.Start());
    std::vector<std::thread> threads;
    for(U t=0;t<4u;++t)threads.emplace_back([&,t]{for(U i=0;i<16u;++i){const auto index=(i+t)%8u;const bool blocking=(i+t)%3u!=0u;const auto res=worker.SubmitWithExclusiveOpen(special,kbase+index,0u,0u,blocking,open);Backing::Check(res.admission==NativeSpecialAdmission::Queued&&res.resource==(blocking?rbase+64u*index:0u));}});
    for(auto& th:threads){th.join();}Backing::Check(worker.Stop()&&loads==8u&&o.publishes==8u&&!o.ReadWord(special+40u));
    for(U i=0;i<8u;++i){const auto r=rbase+64u*i;Backing::Check(o.ReadWord(r+16u)==8u);for(U j=0;j<8u;++j)resources.Release(r);}
    Backing::Check(o.destroys==8u&&!o.ReadWord(special+32u)&&o.Handles().Count()==1u);
    CloseOriginalDisposalArchiveWithServices(special,0u,0x13000u,o,o);ReleaseOriginalArchivePath(o.ReadWord(a0+8u),o);
    Backing::Check(!o.Handles().Count()&&!o.ReadWord(fs+20u)&&o.Shutdown(fs)&&!o.Shutdown(fs)&&o.blocks.size()==4u&&o.locks.empty());
  }
}
