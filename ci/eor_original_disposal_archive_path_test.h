#pragma once
#include "eor_original_disposal_filesystem.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <string>

template<bool RecoveredFileSystem=false> inline void TestOriginalDisposalArchivePaths(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,descriptors,tokens,paths;std::vector<U> opened,prepared,loaded,merged,deleted;
    U next=0x100000u,lock=0,current=0x1235u,mode=0,allocations=0,publishes=0,destroys=0,retries=0,attempts=0,closes=0,reconfigured=0,fs_locks=0,fs_allocators=0,fs_exits=0,fs_registers=0,fs_buffer=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){const auto shift=24u-8u*(a&3u);auto& w=m[a&~3u];w=(w&~(255u<<shift))|((v&255u)<<shift);}
    void Put(U a,const std::string& s){for(U i=0;i<s.size();++i)WriteByte(a+i,static_cast<unsigned char>(s[i]));WriteByte(a+static_cast<U>(s.size()),0u);}
    std::string Get(U a){std::string s;for(U i=0;i<256u;++i){const auto c=ReadByte(a+i);if(!c)return s;s.push_back(static_cast<char>(c));}std::abort();}
    U CallOriginalArchivePathAllocate(U n){Check(!lock&&n&&n<=256u);const U p=next;next+=256u;Check(paths.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0xababababu;return p;}
    void CallOriginalArchivePathFree(U p){Check(!lock&&paths.erase(p)==1u);}
    std::string ExpectedPath(U index){if(mode&128u)return "base/original.arc";const auto suffix=std::to_string(0x300u+index);return "data/"+std::string("ABCDEFGH").substr(0,8u-suffix.size())+suffix+".ARC";}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==12u||n==28u||n==36u));const U p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){Check(!a&&!b&&n&&n<=96u&&align==4u&&!lock);const U p=next;next+=256u;const U d=((mode+allocations++)&1u)?p|1u:p+128u;if(!(d&1u))m[d]=p;Check(descriptors.emplace(d,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return d;}
    void CallOriginalDisposalDescriptorRelease(U d){Check(!lock);if(d)Check(descriptors.erase(d)==1u);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    U CallOriginalThreadCurrentId(){return current;}
    U CallOriginalDisposalCreateSemaphore(U a,U i,U n,U p){Check(!a&&!i&&n==1u&&!p&&tokens.emplace(0x7777u,0u).second);return 0x7777u;}
    void CallOriginalDisposalCloseHandle(U h){Check(h==0x7777u&&tokens.erase(h)==1u);}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U a){Check(!lock&&a==1u&&(t==0u||t==0xffffffffu));if(h==0x7777u){Check(current==0x1235u);current=0x1234u;while(!tokens.at(h))Check(Pump());current=0x1235u;}auto& n=tokens.at(h);if(!n)return 258u;--n;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U p){Check(!lock&&n==1u&&!p);++tokens.at(h);return 1u;}
    U CallOriginalDisposalFileSystem(){if constexpr(RecoveredFileSystem)std::abort();return 0xe000u;}
    void CallOriginalDisposalCloseStream(U f,U fs,U s){if constexpr(RecoveredFileSystem)std::abort();Check(lock==0x82e68588u&&f==0x8888u&&fs==0xe000u&&ReadWord(s));++closes;WriteWord(s,0u);}
    void CallOriginalDisposalOpenStream(U f,U fs,U slot,U path,U format,U flag62,U flags,U flag61,U type,U extra){
      if constexpr(RecoveredFileSystem)std::abort();
      Check(!lock&&f==0x9999u&&fs==0xe000u&&format==0x82002dd0u&&flag62==1u&&flag61==0u&&type==8u&&extra==2u&&ReadWord(0x82ed362cu)==0x2222u);
      const auto index=(slot-0x30020u)/256u;Check(Get(path)==ExpectedPath(index)&&flags==0x400u+index);
      ++attempts;if((mode&64u)&&attempts%2u)return;
      opened.push_back(index);WriteWord(slot,0x50000u+256u*index);
    }
    void CallOriginalFileSystemInitializeAllocator(){Check(!fs_allocators);++fs_allocators;}
    void CallOriginalFileSystemLockInit(U p){Check(p==OriginalFileSystemStorage+24u&&!fs_locks);++fs_locks;}
    void CallOriginalFileSystemRegisterExit(U f){Check(f==0x82cc0798u&&!fs_exits);++fs_exits;}
    U CallOriginalFileSystemBufferConstruct(U p,U count){Check(!lock&&count==65536u&&live.at(p)==28u&&!fs_buffer);fs_buffer=p;return p;}
    void CallOriginalFileSystemRegisterFactory(U fs,U first,U second,U third,U flags,U ext,U fn){
      constexpr U seconds[]={1u,1u,1u,3u,3u,1u,1u},thirds[]={1u,2u,0u,1u,2u,2u,0u};
      Check(!lock&&fs==OriginalFileSystemStorage&&!first&&!ext&&fs_registers<7u&&second==seconds[fs_registers]&&third==thirds[fs_registers]&&flags==(fs_registers<5u?1u:2u)&&fn==(fs_registers<5u?0x826f5d78u:0x826f5968u));
      if(++fs_registers!=7u)return;
      // Fixture-owned registry for lookup verification; actual 826F4ED0
      // registration is the explicitly modeled service above.
      WriteWord(fs+8u,0x90000u);const U keys[]={1u,0x400u,0u,1u};
      for(U i=0;i<4u;++i){const U node=0x90000u+256u*i,record=0x91000u+256u*i,tree=0x92000u+256u*i;WriteWord(node,0u);WriteWord(node+4u,0u);WriteWord(node+20u,keys[i]);WriteWord(node+24u,record);WriteWord(record,0x826f5d78u);WriteWord(record+4u,tree);WriteWord(tree+4u,i<3u?node+256u:0x93000u);}
      WriteWord(0x93000u,0u);WriteWord(0x93004u,0u);WriteWord(0x93018u,0x9998u);WriteWord(0x9301cu,0x93100u);Put(0x93100u,"ARC");
    }
    void CallOriginalFileSystemOtherInitialize(U,U,U,U){std::abort();}
    void CallOriginalFileSystemCloseVirtual(U f,U p){Check(lock==0x82e68588u&&f==0x8888u&&p>=0x80000u&&p<0x80400u);++closes;}
    U CallOriginalFileSystemStreamFactory(U f,U zero,U path,U format,U flags,U third,U type,U extra){
      const U index=flags-0x400u;
      Check(!lock&&!zero&&index<4u&&Get(path)==ExpectedPath(index)&&format==0x82002dd0u&&!third&&type==8u&&extra==2u&&ReadWord(0x82ed362cu)==0x2222u&&fs_registers==7u);
      Check(f==((index==0u&&!(mode&128u))?0x9998u:0x826f5d78u));
      ++attempts;if((mode&64u)&&attempts%2u)return 0u;
      opened.push_back(index);return 0x50000u+256u*index;
    }
    void CallOriginalDisposalOpenRetry(U f,U s){Check(!lock&&f==0xaaaau&&s==0x20000u&&!ReadWord(0x82ed362cu));++retries;}
    void CallOriginalDisposalPrepare(U f,U p,U a,U b){Check(!lock&&f==0x1111u&&!b&&a==0x100u+(p-0x50000u)/256u);prepared.push_back(p);}
    U CallOriginalResourceLoadVirtual(U f,U owner,U request,U count){Check(!lock&&f==0x2222u&&owner==0x82e68584u&&count==0x200u+(request-0x50000u)/256u);loaded.push_back(request);const auto p=request+0x10000u;QueueOriginalWorldActivation(p+20u,p+0x80000u,*this);QueueOriginalWorldActivation(p+20u,p+0x90000u,*this);return p;}
    void CallOriginalDisposalDeleteResource(U f,U p,U n){Check(f==0x3333u&&n==1u&&!ReadWord(p+20u));deleted.push_back(p);}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&p==loaded.front()+0x10000u);if(f==0x4444u)++publishes;else if(f==0x6666u){Check(!ReadWord(p+16u));ClearOriginalEmitterQueue(p+20u,*this);++destroys;}else Check(f==0x5555u);}
    bool Pump(){if(!DequeueOriginalDisposalRing(0x20c8cu,0x9000u,0u,*this))return false;const auto cmd=ReadWord(0x9000u);if(ReadWord(cmd)==1u){const auto slot=ReadWord(cmd+32u);ReleaseVmValue(cmd,36u,36u);(void)SignalOriginalDisposalSemaphore(slot,*this);return true;}Check(ReadWord(cmd)==3u);LoadOriginalDisposalResourceCommandWithStreams(cmd,0x9200u,*this);return true;}
    void CallOriginalDisposalBarrier(U f,U s){Check(f==0x8260da80u&&s==0x20000u);BarrierOriginalDisposalWithQueue(s,0x9100u,*this,OriginalDisposalProducerQueue(*this));}
  };
  constexpr U svc=0x20000u,q=svc+3212u,owner=0x82e68584u,storage=0x7000u;
  for(U mode=0;mode<256u;++mode){
    Ops o;o.mode=mode;const U n=1u+(mode&3u),key=mode&4u?0xffffffffu:0x80000000u;const bool blocking=bool(mode&8u);
    o.m={{svc,0xa000u},{svc+12u,0x1234u},{0xa01cu,0x8260da80u},{q,0x4000u},{q+8u,0x4008u},{q+16u,1u},{q+20u,1u},{q+24u,2u},{q+28u,0u},{q+32u,storage},{owner,0xb000u},{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{owner+52u,0x21000u},{0xb018u,0x2222u},{0xc00cu,0x1111u},{0xd018u,0x3333u},{0xd028u,0x4444u},{0xd040u,0x5555u},{0xd03cu,0x6666u},{0x9000u,0u},{0x9100u,0u},{0x9104u,0u}};
    o.m[0x82e72ddcu]=svc;o.m[0xa05cu]=0xaaaau;o.m[0xe000u]=0xe100u;o.m[0xe104u]=0x9999u;o.m[0xe108u]=0x8888u;
    o.m[owner+48u]=0x7700u;o.Put(0x7700u,"abcdefghijk");o.Put(0x7800u,"data/");o.Put(0x7900u,"base/original.arc");o.Put(0x82063468u,".arc");o.m[OriginalArchiveEmptyPath]=0u;o.m[owner+60u]=0x00000100u;o.m[owner+68u]=0x01000000u;o.m[owner+72u]=0x2222u;o.m[0x82ed362cu]=0u;
    if constexpr(RecoveredFileSystem){
      o.m[OriginalFileSystemGlobal]=0u;o.m[0x82ed31b0u]=0u;o.m[0x82ed31b4u]=0u;
      o.m[OriginalFileSystemVtable+4u]=0x826f4908u;o.m[OriginalFileSystemVtable+8u]=0x826f4148u;o.m[OriginalFileSystemVtable+12u]=0x826ce030u;
      o.Put(0x82073a2cu,"r+b");o.Put(0x82073a28u,"r+");o.Put(0x82002dd0u,"rb");o.Put(0x82002e4cu,"r");o.Put(0x82073a24u,"w+b");o.Put(0x82073a20u,"w+");o.Put(0x82072f00u,"wb");o.Put(0x8204836cu,"w");o.Put(0x82073a1cu,"a+b");o.Put(0x82073a18u,"a+");o.Put(0x82073a14u,"ab");o.Put(0x82048150u,"a");o.Put(0x9800u,"invalid");o.m[0x9900u]=0xdeadbeefu;
    }
    o.tokens={{0x4000u,2u},{0x4008u,0u}};std::vector<U> expected;
    for(U j=0;j<n;++j){const U node=0x21000u+256u*j,archive=0x30000u+256u*j,table=0x40000u+256u*j,object=0x50000u+256u*j,resource=0x60000u+256u*j;
      const bool hit=j==0u||(!(mode&16u)||j%2u);if(hit)expected.insert(expected.begin(),j);
      o.m[node+12u]=j?node-256u:0x21000u+256u*(n-1u);o.m[node+16u]=j+1u<n?node+256u:0u;o.m[node+24u]=archive;
      o.m[archive+28u]=hit||!(mode&32u)?table:0u;o.m[archive+32u]=(mode&32u)?0x80000u+j:0u;o.m[archive+4u]=0x7800u;o.m[archive+8u]=o.CallOriginalArchivePathAllocate(8u);o.Put(o.m[archive+8u],"old.arc");o.m[archive+12u]=0x7900u;o.m[archive+16u]=0xffffffffu;o.m[archive+20u]=0u;o.m[archive+24u]=0x400u+j;
      o.m[table]=1u;o.m[table+4u]=hit?key:1u;o.m[table+8u]=0x100u+j;o.m[table+12u]=0x200u+j;o.m[table+16u]=(mode&128u)?0u:0x300u+j;
      if constexpr(RecoveredFileSystem){if(mode&32u){o.m[archive+32u]=0x80000u+256u*j;o.m[0x80000u+256u*j]=0xc000u;}o.m[0xc048u]=0x8888u;}
      o.m[object]=0xc000u;o.m[resource]=0xd000u;o.m[resource+8u]=0u;o.m[resource+12u]=0u;o.m[resource+16u]=1u;o.m[resource+20u]=0u;
    }
    OriginalDisposalResourceServices<Ops> resources(o);auto queue=OriginalDisposalProducerQueue(o);Ops::Check(resources.Reserve(owner,key)==1u);
    auto open=[&](U a,U i,U m){if constexpr(RecoveredFileSystem)return OpenOriginalDisposalArchiveWithFileSystem(a,i,m,0x9300u,0x9400u,0x9600u,o);else return OpenOriginalDisposalArchiveWithPath(a,i,m,0x9300u,0x9400u,o);};
    // Use the recovered producer, archive request, open, and path functions.
    const auto before=o.m;Ops::Check(!open(owner,0u,0x80000000u)&&o.m==before&&!o.lock);
    const U result=InvokeOriginalDisposalLoadWithPreparation(svc,owner,key,0u,0u,0u,blocking?1u:0u,o,queue,[&](auto,auto p,auto c){PrepareOriginalSpecialDisposalRequestWithOpen(p,c,o,[&](auto a,auto i,auto m){Ops::Check(open(a,i,m));++o.reconfigured;});});
    if(!blocking){Ops::Check(!result&&o.Pump());}else{Ops::Check(result==0x60000u+256u*expected.front());resources.CallOriginalDisposalResourcePublish(owner,result,key);}
    Ops::Check(o.opened==expected&&o.loaded==o.prepared&&o.loaded.size()==expected.size()&&o.deleted.size()+1u==expected.size()&&o.reconfigured==expected.size()&&o.closes==((mode&32u)?expected.size():0u)&&o.retries==((mode&64u)?expected.size():0u)&&!o.ReadWord(0x82ed362cu));
    for(U j=0;j<expected.size();++j)Ops::Check(o.loaded[j]==0x50000u+256u*expected[j]);
    const U retained=0x60000u+256u*expected.front();Ops::Check(o.publishes==1u&&o.live.size()==1u+2u*expected.size()+U(RecoveredFileSystem)&&o.descriptors.empty()&&!o.ReadWord(owner+40u));
    U node=o.ReadWord(retained+20u),tail=o.ReadWord(node+4u),last=0u;
    for(U j=0;j<expected.size();++j){const auto r=0x60000u+256u*expected[j];if(j)Ops::Check(o.deleted[j-1u]==r&&!o.ReadWord(r+20u));for(U k=0;k<2u;++k){Ops::Check(node&&o.ReadWord(node)==r+(k?0x90000u:0x80000u));if(last)Ops::Check(o.ReadWord(node+4u)==last);last=node;node=o.ReadWord(node+8u);}}
    Ops::Check(!node&&last==tail);resources.Release(retained);
    // Same-mode cached stream must not rebuild or reallocate the path.
    const auto index=expected.front(),attempts=o.attempts,allocations=o.next;
    Ops::Check(open(owner,index,(mode&128u)?0u:0x300u+index)&&o.attempts==attempts&&o.next==allocations);
    for(U j=0;j<n;++j)ReleaseOriginalArchivePath(o.ReadWord(0x30000u+256u*j+8u),o);
    if constexpr(RecoveredFileSystem){
      Ops::Check(o.fs_allocators==1u&&o.fs_locks==1u&&o.fs_exits==1u&&o.fs_registers==7u&&o.fs_buffer);
      Ops::Check(!OpenOriginalFileSystemStream(OriginalFileSystemStorage,0x9900u,0x7900u,0x9800u,1u,0u,0u,8u,2u,0x9600u,o,[&](auto,auto,auto,auto){std::abort();})&&o.ReadWord(0x9900u)==0xdeadbeefu);
      o.ReleaseVmValue(o.fs_buffer,28u,28u);
    }
    Ops::Check(o.paths.empty());Ops::Check(o.destroys==1u&&o.live.empty()&&!o.lock&&!o.ReadWord(q+28u)&&o.tokens.at(0x4000u)==2u&&!o.tokens.at(0x4008u));
  }
}

inline void TestOriginalDisposalFileSystem(){TestOriginalDisposalArchivePaths<true>();}
